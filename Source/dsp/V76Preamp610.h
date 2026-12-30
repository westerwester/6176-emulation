// V76 Vintage Channel Strip - "610-B style" two-stage tube preamplifier
//
// Signal flow (per the published 6176 / 2-610 description: one 12AX7A and one
// 6072A per channel, two single-ended class-A stages, variable negative
// feedback, transformer-coupled input and output, feedback-style shelving EQ):
//
//  in -> polarity -> [Mic: pad -15 dB -> mic transformer (500 / 2k load)]
//                    [Line: line pad -20 dB -> line transformer]
//                    [Hi-Z: direct, pickup loading 47k / 2.2M]
//     -> low cut (extra, not on the hardware)
//     -> STAGE 1: 12AX7A, cathode-biased, Gain switch = amount of NFB
//     -> Miller pole -> coupling capacitor -> LEVEL (interstage pot)
//     -> STAGE 2: 6072A, capacitor-coupled grid (blocking), NFB network that
//        contains the LO/HI shelving EQ (zero-delay feedback solve)
//     -> output transformer (load: 15k or 600R when driving the compressor)
#pragma once

#include "V76Tube.h"
#include "V76Transformer.h"

namespace v76
{
struct PreampSettings
{
    int inputMode = 1;      // 0 Mic, 1 Line, 2 Hi-Z
    int impedance = 1;      // Mic: 0 = 500R, 1 = 2k ; Hi-Z: 0 = 47k, 1 = 2.2M
    bool pad = false;       // -15 dB (Mic / Hi-Z)
    int lowCut = 0;         // 0 off, 1 = 50 Hz, 2 = 80 Hz, 3 = 120 Hz
    int gainStep = 2;       // 0..4 -> -10, -5, 0, +5, +10 dB (stage 1 feedback)
    double level = 5.0;     // 0..10 interstage pot
    int loFreq = 0;         // 70 / 100 / 200 Hz
    int hiFreq = 0;         // 4.5 / 7 / 10 kHz
    int loGainStep = 5;     // 0..10 -> -9 -6 -4.5 -3 -1.5 0 1.5 3 4.5 6 9
    int hiGainStep = 5;
    bool load600 = false;   // compressor input loading (join mode)
    bool noise = false;
};

struct PreampTables
{
    static constexpr double eqSteps[11] = { -9.0, -6.0, -4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5, 6.0, 9.0 };
    static constexpr double loFreqs[3] = { 70.0, 100.0, 200.0 };
    static constexpr double hiFreqs[3] = { 4500.0, 7000.0, 10000.0 };
    static constexpr double lowCuts[4] = { 0.0, 50.0, 80.0, 120.0 };
    static constexpr double gainSteps[5] = { -10.0, -5.0, 0.0, 5.0, 10.0 };
};

class Preamp610
{
public:
    // nominal (small-signal, 1 kHz) gain in dB of the whole section
    static double nominalGainDb (const PreampSettings& s) noexcept
    {
        return inputGainDb (s) + stage1GainDb (s.gainStep) + levelDb (s.level) + kStage2Db + kOutXfmrDb
             + (s.load600 ? kLoad600Db : 0.0);
    }

    // Builds the tube tables (once per channel) and sets the oversampled rate.
    // Re-calling with a new rate (oversampling change) is cheap.
    void prepare (double osRate, int channelIndex)
    {
        fs = osRate;
        if (! tablesReady || builtFor != channelIndex)
        {
            tol = Tolerance::forChannel (channelIndex);
            noiseGen.seed ((uint64_t) 0x610610 + (uint64_t) channelIndex * (uint64_t) 977);

            TriodeModel m1 = TriodeModel::ecc83();
            m1.mu *= tol.tubeMu; m1.kg1 *= tol.tubeKg1;
            TriodeCircuit c1;
            c1.bPlus = 250.0; c1.rPlate = 100.0e3; c1.rCathode = 1.5e3 * (1.0 + tol.biasShift);
            c1.cCathode = 22.0e-6; c1.rGridSource = 10.0e3; c1.gridK = 1.0e-3;
            table1.build (m1, c1);

            TriodeModel m2 = TriodeModel::t6072();
            m2.mu *= tol.tubeMu; m2.kg1 *= tol.tubeKg1;
            TriodeCircuit c2;
            c2.bPlus = 300.0; c2.rPlate = 33.0e3; c2.rCathode = 1.5e3 * (1.0 - tol.biasShift);
            c2.cCathode = 47.0e-6; c2.rGridSource = 22.0e3; c2.gridK = 1.5e-3;
            table2.build (m2, c2, -100.0, 60.0);
            tablesReady = true;
            builtFor = channelIndex;
        }

        a1 = table1.getOpenLoopGain();
        a2 = table2.getOpenLoopGain();
        stage1.init (&table1, fs, false);
        stage2.init (&table2, fs, true, 0.1e-6, 470.0e3);

        miller1.setCutoff (55000.0, fs);
        miller2.setCutoff (80000.0, fs);
        couple12.setCutoff (3.4, fs);
        outDc.setCutoff (2.0, fs);
        hizLoad.setCutoff (14000.0, fs);
        for (auto& t : { &micXfmr, &lineXfmr, &outXfmr }) t->prepare (fs);

        const int ramp = (int) (0.02 * fs);
        for (auto* s : { &inGain, &beta1, &levelGain, &loDb, &hiDb, &outGain })
            s->setRampLength (ramp);
        modeFade.setRampLength ((int) (0.004 * fs));

        applySettings (settings, true);
        reset();
    }

    void reset() noexcept
    {
        stage1.reset(); stage2.reset();
        miller1.reset(); miller2.reset(); couple12.reset(); outDc.reset(); hizLoad.reset();
        micXfmr.reset(); lineXfmr.reset(); outXfmr.reset();
        lowCut.reset(); loShelf.reset(); hiShelf.reset();
        activeMode = settings.inputMode;
        modeFade.setImmediate (1.0);
    }

    void setSettings (const PreampSettings& s, bool immediate = false) noexcept
    {
        applySettings (s, immediate);
    }

    void setOversamplingNoiseScale (double factor) noexcept { noiseScale = std::sqrt (std::max (1.0, factor)); }

    // line volts in -> line volts out
    inline double process (double v) noexcept
    {
        // input selector with a short mute-crossfade on mode change (relay-like, click-free)
        if (activeMode != settings.inputMode)
        {
            modeFade.setTarget (0.0);
            if (modeFade.getCurrent() <= 0.0 && ! modeFade.isSmoothing())
            {
                activeMode = settings.inputMode;
                configureInput();
                modeFade.setTarget (1.0);
            }
        }
        const double fade = modeFade.next();
        double x = v * inGain.next() * fade;
        switch (activeMode)
        {
            case 0:  x = micXfmr.process (x); break;
            case 1:  x = lineXfmr.process (x); break;
            default: x = hizLoading ? hizLoad.lp (x) : x; break;
        }
        if (lowCutOn) x = lowCut.highpass (x);
        if (settings.noise) x += noiseGen.gaussian() * kGridNoiseVrms * noiseScale;

        // ---- stage 1 : 12AX7A with switchable negative feedback
        const double b1 = beta1.next();
        double y1 = stage1.process (x, b1, 0.0);
        y1 = miller1.lp (y1);
        y1 = couple12.hp (y1);

        // ---- level pot (interstage)
        const double g2in = y1 * levelGain.next();

        // ---- stage 2 : 6072A with the shelving EQ inside its feedback network
        if (loDb.isSmoothing() || hiDb.isSmoothing())
            updateShelves (loDb.next(), hiDb.next());
        const double aL = loShelf.instGain(), bL = loShelf.instOffset();
        const double aH = hiShelf.instGain(), bH = hiShelf.instOffset();
        const double invG2 = 1.0 / kStage2Gain;
        const double fbA = aH * aL * invG2 - 1.0 / a2;
        const double fbB = (aH * bL + bH) * invG2;
        const double y2 = stage2.process (g2in, fbA, fbB);
        hiShelf.process (loShelf.process (y2)); // commit feedback-network state

        double out = miller2.lp (y2);
        out = outDc.hp (out) * outGain.next();
        return outXfmr.process (out);
    }

    double getBiasShift() const noexcept { return stage1.getBiasShift() + stage2.getBiasShift(); }

    static double inputGainDb (const PreampSettings& s) noexcept
    {
        switch (s.inputMode)
        {
            case 0:  return (s.impedance == 0 ? 8.3 : 10.0) + (s.pad ? -15.0 : 0.0);
            case 1:  return -20.0;
            default: return -6.0 + (s.pad ? -15.0 : 0.0);
        }
    }
    static double stage1GainDb (int step) noexcept { return 24.0 + PreampTables::gainSteps[clampv (step, 0, 4)]; }
    static double levelDb (double level) noexcept
    {
        const double l = clampv (level, 0.0, 10.0);
        return l <= 0.001 ? -120.0 : 40.0 * std::log10 (l / 10.0);
    }

private:
    static constexpr double kStage2Db = 14.0;
    static constexpr double kStage2Gain = 5.011872336272722; // 14 dB
    static constexpr double kOutXfmrDb = -6.020599913279624; // 2:1 step-down
    static constexpr double kLoad600Db = -1.1;
    static constexpr double kGridNoiseVrms = 0.9e-6;

    void applySettings (const PreampSettings& s, bool immediate) noexcept
    {
        const bool inputChanged = s.inputMode != settings.inputMode || s.impedance != settings.impedance;
        settings = s;

        const double g1 = dbToGain (stage1GainDb (s.gainStep));
        const double b1 = std::max (0.0, 1.0 / g1 - 1.0 / a1);
        const double inG = dbToGain (inputGainDb (s));
        const double lv = dbToGain (levelDb (s.level));
        const double lo = PreampTables::eqSteps[clampv (s.loGainStep, 0, 10)];
        const double hi = PreampTables::eqSteps[clampv (s.hiGainStep, 0, 10)];
        const double og = dbToGain (kOutXfmrDb + (s.load600 ? kLoad600Db : 0.0));

        if (immediate)
        {
            inGain.setImmediate (inG); beta1.setImmediate (b1); levelGain.setImmediate (lv);
            loDb.setImmediate (lo); hiDb.setImmediate (hi); outGain.setImmediate (og);
            activeMode = s.inputMode;
            configureInput();
        }
        else
        {
            inGain.setTarget (inG); beta1.setTarget (b1); levelGain.setTarget (lv);
            loDb.setTarget (lo); hiDb.setTarget (hi); outGain.setTarget (og);
            if (inputChanged && activeMode == s.inputMode) configureInput();
        }

        lowCutOn = s.lowCut > 0;
        if (lowCutOn) lowCut.set (PreampTables::lowCuts[clampv (s.lowCut, 0, 3)], 0.62, fs);
        updateShelves (loDb.getCurrent(), hiDb.getCurrent());

        TransformerSpec ot;
        ot.lfCorner = 3.0; ot.psiSat = 0.11 * tol.xfmrSat; ot.satAmount = 1.0;
        ot.hfFreq = s.load600 ? 70000.0 : 55000.0;
        ot.hfQ = s.load600 ? 0.62 : 0.85;
        outXfmr.setSpec (ot);
    }

    void configureInput() noexcept
    {
        TransformerSpec mt;
        if (settings.impedance == 0) { mt.lfCorner = 3.0; mt.hfFreq = 70000.0; mt.hfQ = 0.55; }
        else                         { mt.lfCorner = 6.0; mt.hfFreq = 42000.0; mt.hfQ = 1.10; }
        mt.psiSat = 0.035 * tol.xfmrSat;
        micXfmr.setSpec (mt);

        TransformerSpec lt;
        lt.lfCorner = 4.0; lt.psiSat = 0.30 * tol.xfmrSat; lt.hfFreq = 60000.0; lt.hfQ = 0.75;
        lineXfmr.setSpec (lt);

        hizLoading = (settings.impedance == 0);
    }

    void updateShelves (double lo, double hi) noexcept
    {
        // the feedback network holds the *inverse* shelf, so the closed loop
        // response is the shelf itself (exactly at small signal)
        const double lf = PreampTables::loFreqs[clampv (settings.loFreq, 0, 2)];
        const double hf = PreampTables::hiFreqs[clampv (settings.hiFreq, 0, 2)];
        loShelf.set (ShelfSvf::Type::low, lf, 0.6, -lo, fs);
        hiShelf.set (ShelfSvf::Type::high, hf, 0.6, -hi, fs);
    }

    PreampSettings settings;
    Tolerance tol;
    TubeTable table1, table2;
    TubeStage stage1, stage2;
    Transformer micXfmr, lineXfmr, outXfmr;
    OnePole miller1, miller2, couple12, outDc, hizLoad;
    Svf lowCut;
    ShelfSvf loShelf, hiShelf;
    LinearSmoother inGain, beta1, levelGain, loDb, hiDb, outGain, modeFade;
    Noise noiseGen;
    double fs = 48000.0, a1 = 60.0, a2 = 20.0, noiseScale = 1.0;
    int activeMode = 1, builtFor = -1;
    bool lowCutOn = false, hizLoading = false, tablesReady = false;
};

} // namespace v76
