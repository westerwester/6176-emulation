// V76 Vintage Channel Strip - "1176LN style" FET limiting amplifier
//
// Topology (per the published description of the 1176LN: a FET forms the
// bottom leg of a voltage divider ahead of a preamp stage; feedback-style
// compression; class-A output stage into an output transformer):
//
//  in -> INPUT ladder attenuator -> input transformer -> divider [Rs | FET]
//     -> class-A preamp (node) -> OUTPUT attenuator -> class-A output amp
//     -> output transformer -> out
//                     |
//  node -> rectifier -> ratio/threshold network -> attack R -> C (hold) -> FET gate
//                                                   release R ---^
//
// FET: JFET triode-region law  Id = 2*beta*Vov*Vds + beta*(2*kappa-1)*Vds^2.
// The drain-to-gate linearisation network (kappa ~ 0.5) cancels most of the
// Vds^2 term; the residual (epsilon) gives the level- and GR-dependent even
// harmonics. The divider is solved exactly (closed-form quadratic) per sample.
//
// Sidechain: the detector is fed from the preamp output (feedback topology),
// so the OUTPUT control does not change the amount of compression. The hold
// capacitor charges through the attack resistor (20 us .. 800 us) and is
// always drained through the release resistor (50 ms .. 1.1 s); a second,
// slower charge reservoir gives the programme-dependent (two-stage) release.
// Ratio buttons move threshold and ratio together (higher ratio = higher
// threshold), as on the hardware. All-Buttons-In shifts the bias points:
// more FET distortion, slower attack with gain-reduction overshoot.
#pragma once

#include "V76Transformer.h"

namespace v76
{
struct CompSettings
{
    double inputDb = -24.0;   // input attenuator, -48 .. 0 dB
    double outputDb = -12.0;  // output attenuator, -48 .. 0 dB
    double attack = 3.0;      // 0..7 (< 0.6 = OFF detent), 7 = fastest
    double release = 4.0;     // 1..7, 7 = fastest
    int ratio = 2;            // 0 BP, 1 "1" (no GR), 2 4:1, 3 8:1, 4 12:1, 5 20:1, 6 All
    bool noise = false;
};

class Fet1176
{
public:
    static constexpr int kMaxCh = 2;
    static constexpr double kNodeGainDb = 20.0; // input -> node at no GR
    static constexpr double kOutGainDb = 20.0;  // output attenuator -> out

    static double nominalGainDb (const CompSettings& s) noexcept
    {
        if (s.ratio == 0) return 0.0;
        return s.inputDb + kNodeGainDb + s.outputDb + kOutGainDb;
    }
    static bool isAttackOff (double a) noexcept { return a < 0.6; }
    static double attackSeconds (double knob) noexcept
    {
        const double k = clampv (knob, 1.0, 7.0);
        return 800.0e-6 * std::pow (20.0 / 800.0, (k - 1.0) / 6.0);
    }
    static double releaseSeconds (double knob) noexcept
    {
        const double k = clampv (knob, 1.0, 7.0);
        return 1.1 * std::pow (0.05 / 1.1, (k - 1.0) / 6.0);
    }

    void prepare (double osRate, int numChannels)
    {
        fs = osRate;
        nch = clampv (numChannels, 1, kMaxCh);
        for (int c = 0; c < kMaxCh; ++c)
        {
            auto& ch = chans[(size_t) c];
            ch.tol = Tolerance::forChannel (c);
            ch.noise.seed ((uint64_t) 0x1176 + (uint64_t) c * (uint64_t) 31337);
            TransformerSpec ti;
            ti.lfCorner = 5.0; ti.psiSat = 0.16 * ch.tol.xfmrSat; ti.hfFreq = 65000.0; ti.hfQ = 0.8;
            ch.inX.prepare (fs); ch.inX.setSpec (ti);
            TransformerSpec to;
            to.lfCorner = 3.5; to.psiSat = 0.26 * ch.tol.xfmrSat; to.hfFreq = 75000.0; to.hfQ = 0.7;
            ch.outX.prepare (fs); ch.outX.setSpec (to);
            ch.nodeDc.setCutoff (3.0, fs);
        }
        const int ramp = (int) (0.02 * fs);
        inGain.setRampLength (ramp);
        outGain.setRampLength (ramp);
        aOvershoot = 1.0 - std::exp (-1.0 / (0.012 * fs));
        aSlowUp = 1.0 - std::exp (-1.0 / (0.6 * fs));
        applySettings (settings, true);
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : chans)
        {
            ch.inX.reset(); ch.outX.reset(); ch.nodeDc.reset();
            ch.vc = ch.vslow = ch.vlp = ch.vov = 0.0;
            ch.abiGain = 1.0;
            ch.node = 0.0;
        }
    }

    void setSettings (const CompSettings& s, bool immediate = false) noexcept { applySettings (s, immediate); }
    void setOversamplingNoiseScale (double factor) noexcept { noiseScale = std::sqrt (std::max (1.0, factor)); }
    void setLinked (bool l) noexcept { linked = l; }

    // Audio path for one channel at the current control voltage.
    inline double processAudio (int c, double v) noexcept
    {
        auto& ch = chans[(size_t) c];
        double x = ch.inX.process (v * (c == 0 ? inGain.next() : inGain.getCurrent()));
        const double vf = x * kFetIn;

        // FET divider: a*Vds^2 + b*Vds - vf = 0  (normalised to Rs = 1)
        const double vov = ch.vov;
        const double K = kK * ch.tol.fetK;
        const double cond = vov / (vov + kV0);
        const double a = -0.5 * K * epsilon * ch.tol.fetEps * cond;
        const double b = 1.0 + K * vov;
        double disc = b * b + 4.0 * a * vf;
        disc = disc > 1.0e-12 ? disc : 1.0e-12;
        const double vds = 2.0 * vf / (b + std::sqrt (disc));

        double node = vds * kPreGain;
        if (settings.noise) node += ch.noise.gaussian() * kNodeNoiseVrms * noiseScale;
        node = classA (node, 12.0, 10.0, preC2);
        node = ch.nodeDc.hp (node);
        ch.node = node;

        // All-Buttons-In: the shifted bias points modulate the gain of the
        // amplifier after the detector tap on every onset (not regulated by the
        // feedback loop) -> the characteristic "suck" / meter slam.
        if (overshoot > 0.0) node *= ch.abiGain;

        double out = node * (c == 0 ? outGain.next() : outGain.getCurrent()) * kOutGain;
        out = classA (out, 17.5, 16.0, 0.0004);
        return ch.outX.process (out);
    }

    // Detector / timing update, once per (oversampled) sample after all channels.
    inline void updateSidechain() noexcept
    {
        if (linked && nch > 1)
        {
            double s = 0.0;
            for (int c = 0; c < nch; ++c) s = std::max (s, std::abs (chans[(size_t) c].node));
            updateChannel (chans[0], s);
            for (int c = 1; c < nch; ++c)
            {
                chans[(size_t) c].vc = chans[0].vc; chans[(size_t) c].vslow = chans[0].vslow;
                chans[(size_t) c].vlp = chans[0].vlp; chans[(size_t) c].vov = chans[0].vov;
                chans[(size_t) c].abiGain = chans[0].abiGain;
            }
        }
        else
        {
            for (int c = 0; c < nch; ++c) updateChannel (chans[(size_t) c], std::abs (chans[(size_t) c].node));
        }
    }

    double getGainReductionDb (int c) const noexcept
    {
        const auto& ch = chans[(size_t) clampv (c, 0, kMaxCh - 1)];
        return kDbPerOctave * std::log2 (1.0 + kK * ch.tol.fetK * ch.vov) - kDbPerOctave * std::log2 (ch.abiGain);
    }
    double getNodeLevel (int c) const noexcept { return chans[(size_t) c].node; }
    bool isAllButtons() const noexcept { return settings.ratio == 6; }

private:
    struct Channel
    {
        Transformer inX, outX;
        OnePole nodeDc;
        Noise noise;
        Tolerance tol;
        double vc = 0, vslow = 0, vlp = 0, vov = 0, node = 0, abiGain = 1.0;
    };

    static inline double classA (double x, double vPos, double vNeg, double c2) noexcept
    {
        // single-ended class-A stage: small square-law term + asymmetric soft rails
        x = x + c2 * x * x;
        const double v = x >= 0.0 ? vPos : vNeg;
        const double u = x / v;
        if (std::abs (u) < 0.25)
        {
            const double u2 = u * u; // tanh series, error < 1e-9 here
            return v * u * (1.0 - u2 * (1.0 / 3.0 - u2 * (2.0 / 15.0 - u2 * (17.0 / 315.0))));
        }
        return v * std::tanh (u);
    }

    inline void updateChannel (Channel& ch, double s) noexcept
    {
        const double Kc = kK * ch.tol.fetK;
        if (active && s > kneeStart)
        {
            const double d = kDbPerOctave * std::log2 (s * invVth); // level over threshold, dB
            double over;
            if (d >= 0.5 * knee) over = d;
            else { const double t = d + 0.5 * knee; over = t * t / (2.0 * knee); }
            const double grT = std::min (kMaxGrDb, (ratioValue - 1.0) * over);
            const double grC = kDbPerOctave * std::log2 (1.0 + Kc * ch.vc);
            if (grT > grC)
            {
                // The hold capacitor charge is integrated in the log (dB) domain: the
                // discrete-time feedback loop then converges monotonically for any
                // ratio (loop factor 1 - a*R stays in [0, 1)), while the closed-loop
                // attack time follows the ATTACK control.
                const double grN = grC + aAttack * (grT - grC);
                ch.vc = (std::exp2 (grN * kOctavesPerDb) - 1.0) / Kc;
            }
        }
        // release: hold capacitor drained through the release resistor
        const double floorV = kLambda * ch.vslow;
        if (ch.vc > floorV) ch.vc -= aRelease * (ch.vc - floorV);
        // slow reservoir (programme-dependent release)
        if (ch.vc > ch.vslow) ch.vslow += aSlowUp * (ch.vc - ch.vslow);
        else ch.vslow -= aSlowDown * ch.vslow;
        ch.vov = ch.vc;
        // All-Buttons-In transient gain dip (see processAudio)
        if (overshoot > 0.0)
        {
            ch.vlp += aOvershoot * (ch.vc - ch.vlp);
            const double ex = ch.vc - ch.vlp;
            ch.abiGain = 1.0 / (1.0 + overshoot * Kc * (ex > 0.0 ? ex : 0.0));
        }
        else
        {
            ch.vlp = ch.vc;
            ch.abiGain = 1.0;
        }
    }

    void applySettings (const CompSettings& s, bool immediate) noexcept
    {
        settings = s;
        const double ig = dbToGain (clampv (s.inputDb, -48.0, 0.0));
        const double og = dbToGain (clampv (s.outputDb, -48.0, 0.0));
        if (immediate) { inGain.setImmediate (ig); outGain.setImmediate (og); }
        else { inGain.setTarget (ig); outGain.setTarget (og); }

        const int r = clampv (s.ratio, 0, 6);
        active = r >= 2 && ! isAttackOff (s.attack);
        // index:            BP   1    4     8     12    20    All
        static const double ratios[7]   = { 1, 1, 4.0, 8.0, 12.0, 20.0, 16.0 };
        static const double thrDb[7]    = { 0, 0, 0.0, 4.5, 7.5, 9.0, 0.5 };
        static const double knees[7]    = { 6, 6, 6.0, 5.0, 4.0, 3.0, 3.0 };
        static const double atkScale[7] = { 1, 1, 1.0, 1.1, 1.2, 1.35, 1.5 };
        ratioValue = ratios[r];
        knee = knees[r];
        const double vth = kVth4 * dbToGain (thrDb[r]);
        invVth = 1.0 / vth;
        kneeStart = vth * dbToGain (-0.5 * knee);
        const bool abi = (r == 6);
        epsilon = abi ? 0.20 : 0.045;
        preC2 = abi ? 0.0045 : 0.0015;
        overshoot = abi ? 0.8 : 0.0;
        const double ta = attackSeconds (s.attack) * atkScale[r];
        const double tr = releaseSeconds (s.release) * (abi ? 0.8 : 1.0) * kReleaseCal;
        // closed-loop attack time ~ ta  =>  per-sample step a0 / R   (a0 < 1 keeps the loop monotonic)
        aAttack = (1.0 - std::exp (-1.0 / (ta * fs))) / std::max (1.0, ratioValue - 1.0);
        aRelease = 1.0 - std::exp (-1.0 / (tr * fs));
        aSlowDown = 1.0 - std::exp (-1.0 / (3.0 * tr * fs));
    }

    // calibration constants
    static constexpr double kFetIn = 0.03;              // network attenuation into the FET divider
    static constexpr double kPreGain = 10.0 / kFetIn;   // preamp: +20 dB input->node overall
    static constexpr double kOutGain = 10.0;            // +20 dB output amplifier
    static constexpr double kK = 60.0;                  // 2*beta*Rs (1/V): GR law 20log10(1 + K*Vov)
    static constexpr double kV0 = 0.05;                 // conduction smoothing near pinch-off (V)
    static constexpr double kVth4 = 0.55;               // 4:1 threshold at the node (V peak)
    static constexpr double kLambda = 0.20;             // programme-dependent release floor
    static constexpr double kNodeNoiseVrms = 0.10e-3;
    static constexpr double kMaxGrDb = 38.0;            // FET fully conducting (gate at 0 V)
    static constexpr double kReleaseCal = 0.53;         // RC -> measured "63 % recovery" calibration (tests)
    static constexpr double kDbPerOctave = 6.020599913279624;
    static constexpr double kOctavesPerDb = 0.16609640474436813;

    std::array<Channel, kMaxCh> chans;
    CompSettings settings;
    LinearSmoother inGain, outGain;
    double fs = 48000.0, noiseScale = 1.0;
    double ratioValue = 4.0, knee = 6.0, invVth = 1.0, kneeStart = 0.0;
    double epsilon = 0.045, preC2 = 0.0015, overshoot = 0.0;
    double aAttack = 0.1, aRelease = 0.001, aSlowUp = 0.0, aSlowDown = 0.0, aOvershoot = 0.0;
    int nch = 2;
    bool linked = true, active = true;
};

} // namespace v76
