// V76 Vintage Channel Strip - complete engine (framework independent)
//
//  in -> input trim -> polarity -> [ up-sample x1..x16 ]
//     -> JOIN:    610 preamp -> 1176 limiter      (hardware "Join" routing)
//     -> REVERSE: 1176 limiter -> 610 preamp      (extra routing option)
//     -> [ down-sample ] -> auto gain -> wet/dry mix (latency-aligned dry)
//     -> output trim -> out
#pragma once

#include "V76Oversampler.h"
#include "V76Preamp610.h"
#include "V76Fet1176.h"

namespace v76
{
struct StripSettings
{
    bool preOn = true;
    bool polarity = false;
    PreampSettings pre;
    CompSettings comp;
    int routing = 0;          // 0 = 610 -> 1176, 1 = 1176 -> 610
    double mix = 1.0;         // 0..1
    double inTrimDb = 0.0;
    double outTrimDb = 0.0;
    bool autoGain = false;
    bool link = true;
    int osStages = 2;         // 0..4 -> 1x..16x
    bool noise = false;
};

struct StripMeters
{
    int numChannels = 0;
    double inPeak[2] {};      // digital peak, linear
    double outPeak[2] {};
    double grDb = 0.0;        // max over channels at block end
    double grPeakDb = 0.0;    // max during block
    double preAvgV = 0.0;     // rectified average on the 610 output (line volts)
    double compAvgV = 0.0;    // rectified average on the 1176 output (line volts)
};

class ChannelStripEngine
{
public:
    static constexpr int kMaxCh = 2;
    static constexpr int kChunk = 256;
    static constexpr double kAutoGainRangeDb = 36.0;

    void prepare (double sampleRate, int maxBlockSize, int numChannels)
    {
        baseRate = sampleRate;
        nch = clampv (numChannels, 1, kMaxCh);
        (void) maxBlockSize; // processing is chunked internally
        for (int c = 0; c < kMaxCh; ++c)
        {
            os[(size_t) c].prepare (kChunk);
            dry[(size_t) c].prepare (512);
            baseBuf[(size_t) c].assign (kChunk, 0.0);
            dryBuf[(size_t) c].assign (kChunk, 0.0);
            wetBuf[(size_t) c].assign (kChunk, 0.0);
        }
        const int ramp = (int) (0.02 * baseRate);
        for (auto* s : { &inTrim, &outTrim, &mixS, &autoG, &polS, &preMix, &compMix })
            s->setRampLength (ramp);
        currentStages = -1;
        configureOversampling (settings.osStages);
        applySettings (settings, true);
    }

    void reset() noexcept
    {
        for (int c = 0; c < kMaxCh; ++c)
        {
            os[(size_t) c].reset();
            dry[(size_t) c].reset();
            pre[(size_t) c].reset();
        }
        comp.reset();
    }

    // Call from the audio thread before process(); cheap, allocation free.
    void setSettings (const StripSettings& s) noexcept
    {
        if (s.osStages != currentStages) configureOversampling (s.osStages);
        applySettings (s, false);
    }

    int getLatencySamples() const noexcept { return os[0].getLatencySamples(); }
    int getOversamplingFactor() const noexcept { return os[0].getFactor(); }
    double getNominalGainDb() const noexcept { return nominalDb; }
    const StripMeters& getMeters() const noexcept { return meters; }

    static double nominalGainDb (const StripSettings& s) noexcept
    {
        double g = s.inTrimDb;
        PreampSettings p = s.pre;
        p.load600 = p.load600 && s.routing == 0 && s.comp.ratio != 0;
        if (s.preOn) g += Preamp610::nominalGainDb (p);
        g += Fet1176::nominalGainDb (s.comp);
        return g;
    }

    template <typename Sample>
    void process (Sample* const* io, int numChannels, int numSamples) noexcept
    {
        const int chs = std::min (numChannels, nch);
        meters.numChannels = chs;
        for (int c = 0; c < 2; ++c) { meters.inPeak[c] = 0.0; meters.outPeak[c] = 0.0; }
        meters.grPeakDb = 0.0;
        double preSum = 0.0, compSum = 0.0;
        long count = 0;

        const double vpu = AnalogRef::voltsPerUnit();
        const double invVpu = 1.0 / vpu;
        const int factor = os[0].getFactor();

        for (int off = 0; off < numSamples; off += kChunk)
        {
            const int n = std::min (kChunk, numSamples - off);

            // ---- base rate input stage
            for (int c = 0; c < chs; ++c)
            {
                auto* b = baseBuf[(size_t) c].data();
                auto* d = dryBuf[(size_t) c].data();
                const Sample* src = io[c] + off;
                for (int i = 0; i < n; ++i)
                {
                    const double x = (double) src[i];
                    meters.inPeak[c] = std::max (meters.inPeak[c], std::abs (x));
                    d[i] = dry[(size_t) c].process (x);
                }
                // trims/polarity are smoothed per sample (channel 0 drives the smoothers)
                for (int i = 0; i < n; ++i)
                {
                    const double g = (c == 0) ? inTrim.next() * polS.next() : trimHist[(size_t) i];
                    if (c == 0) trimHist[(size_t) i] = g;
                    b[i] = (double) src[i] * g * vpu;
                }
            }

            // ---- oversampled analog section
            double* top[kMaxCh] = { nullptr, nullptr };
            for (int c = 0; c < chs; ++c) top[c] = os[(size_t) c].upsample (baseBuf[(size_t) c].data(), n);
            const int N = n * factor;
            for (int j = 0; j < N; ++j)
            {
                const double pm = preMix.next();
                const double cm = compMix.next();
                const bool preActive = pm > 0.0 || preMix.isSmoothing();
                const bool compActive = cm > 0.0 || compMix.isSmoothing();
                for (int c = 0; c < chs; ++c)
                {
                    double s = top[c][j];
                    if (settings.routing == 0)
                    {
                        if (preActive) s = s + pm * (pre[(size_t) c].process (s) - s);
                        preSum += std::abs (s);
                        if (compActive) s = s + cm * (comp.processAudio (c, s) - s);
                        compSum += std::abs (s);
                    }
                    else
                    {
                        if (compActive) s = s + cm * (comp.processAudio (c, s) - s);
                        compSum += std::abs (s);
                        if (preActive) s = s + pm * (pre[(size_t) c].process (s) - s);
                        preSum += std::abs (s);
                    }
                    top[c][j] = s;
                }
                if (compActive) comp.updateSidechain();
                if ((j & 15) == 0)
                    for (int c = 0; c < chs; ++c) meters.grPeakDb = std::max (meters.grPeakDb, comp.getGainReductionDb (c));
            }
            count += (long) N * chs;

            // ---- back to base rate, output stage
            for (int c = 0; c < chs; ++c)
                os[(size_t) c].downsample (top[c], wetBuf[(size_t) c].data(), n);
            for (int i = 0; i < n; ++i)
            {
                const double ag = autoG.next();
                const double mx = mixS.next();
                const double ot = outTrim.next();
                for (int c = 0; c < chs; ++c)
                {
                    const double w = wetBuf[(size_t) c][(size_t) i] * invVpu * ag;
                    const double y = (w * mx + dryBuf[(size_t) c][(size_t) i] * (1.0 - mx)) * ot;
                    meters.outPeak[c] = std::max (meters.outPeak[c], std::abs (y));
                    io[c][off + i] = (Sample) y;
                }
            }
        }

        double gr = 0.0;
        for (int c = 0; c < chs; ++c) gr = std::max (gr, comp.getGainReductionDb (c));
        meters.grDb = settings.comp.ratio >= 1 ? gr : 0.0;
        if (count > 0)
        {
            meters.preAvgV = preSum / (double) count;
            meters.compAvgV = compSum / (double) count;
        }
    }

private:
    void configureOversampling (int stages) noexcept
    {
        currentStages = clampv (stages, 0, Oversampler::kMaxStages);
        for (int c = 0; c < kMaxCh; ++c)
        {
            os[(size_t) c].setNumStages (currentStages);
            dry[(size_t) c].setDelay (os[(size_t) c].getLatencySamples());
            dry[(size_t) c].reset();
        }
        const double osRate = baseRate * (double) (1 << currentStages);
        for (int c = 0; c < kMaxCh; ++c)
        {
            pre[(size_t) c].prepare (osRate, c);
            pre[(size_t) c].setOversamplingNoiseScale ((double) (1 << currentStages));
        }
        comp.prepare (osRate, nch);
        comp.setOversamplingNoiseScale ((double) (1 << currentStages));
        const int ramp = (int) (0.01 * osRate);
        preMix.setRampLength (ramp);
        compMix.setRampLength (ramp);
        forceImmediate = true;
    }

    void applySettings (const StripSettings& s, bool immediate) noexcept
    {
        immediate = immediate || forceImmediate;
        forceImmediate = false;
        settings = s;

        StripSettings eff = s;
        eff.pre.noise = s.noise;
        eff.comp.noise = s.noise;
        eff.pre.load600 = s.pre.load600 && s.routing == 0 && s.comp.ratio != 0;
        for (int c = 0; c < kMaxCh; ++c) pre[(size_t) c].setSettings (eff.pre, immediate);
        comp.setSettings (eff.comp, immediate);
        comp.setLinked (s.link);

        nominalDb = nominalGainDb (s);
        const double ag = s.autoGain ? dbToGain (clampv (-nominalDb, -kAutoGainRangeDb, kAutoGainRangeDb)) : 1.0;
        const double it = dbToGain (s.inTrimDb);
        const double ot = dbToGain (s.outTrimDb);
        const double pol = s.polarity ? -1.0 : 1.0;
        const double pm = s.preOn ? 1.0 : 0.0;
        const double cm = s.comp.ratio == 0 ? 0.0 : 1.0;
        const double mx = clampv (s.mix, 0.0, 1.0);
        if (immediate)
        {
            inTrim.setImmediate (it); outTrim.setImmediate (ot); autoG.setImmediate (ag);
            polS.setImmediate (pol); preMix.setImmediate (pm); compMix.setImmediate (cm); mixS.setImmediate (mx);
        }
        else
        {
            inTrim.setTarget (it); outTrim.setTarget (ot); autoG.setTarget (ag);
            polS.setTarget (pol); preMix.setTarget (pm); compMix.setTarget (cm); mixS.setTarget (mx);
        }
    }

    std::array<Oversampler, kMaxCh> os;
    std::array<DelayLine, kMaxCh> dry;
    std::array<Preamp610, kMaxCh> pre;
    Fet1176 comp;
    std::array<std::vector<double>, kMaxCh> baseBuf, dryBuf, wetBuf;
    std::array<double, kChunk> trimHist {};
    LinearSmoother inTrim, outTrim, mixS, autoG, polS, preMix, compMix;
    StripSettings settings;
    StripMeters meters;
    double baseRate = 48000.0, nominalDb = 0.0;
    int nch = 2, currentStages = -1;
    bool forceImmediate = true;
};

} // namespace v76
