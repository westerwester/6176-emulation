// V76 Vintage Channel Strip - audio transformer model
//
// Equivalent circuit (secondary referred, normalised to unity mid-band gain):
//   source -> [magnetising inductance Lm, non-linear in flux] -> leakage L / winding C
//
//   out = vin - i_m(psi),  d(psi)/dt = out,   i_m = wc * psiSat * S(psi / psiSat)
//
// S() is an odd, monotonic, exponentially stiffening magnetisation law
// (truncated sinh). Because the flux is the integral of the voltage, core
// saturation rises ~12 dB/octave towards low frequencies and with level:
// the characteristic transformer low-end "weight" and LF distortion.
// The leakage-inductance / winding-capacitance resonance is a 2nd-order
// low-pass whose Q depends on the load (e.g. mic impedance switch).
// Solved with the trapezoidal rule + Newton (no unit-delay feedback).
#pragma once

#include "V76Filters.h"

namespace v76
{
struct TransformerSpec
{
    double lfCorner = 4.0;     // Hz, magnetising-inductance high-pass corner
    double psiSat = 0.15;      // V*s at which the core starts to saturate
    double satAmount = 1.0;    // scales non-linear magnetisation terms
    double hfFreq = 60000.0;   // Hz, leakage/capacitance resonance
    double hfQ = 0.707;
};

class Transformer
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        T = 1.0 / fs;
        update();
        reset();
    }
    void setSpec (const TransformerSpec& s) noexcept
    {
        spec = s;
        update();
    }
    void reset() noexcept
    {
        psi = 0.0;
        outPrev = 0.0;
        hf.reset();
    }

    inline double process (double vin) noexcept
    {
        // Solve: p = psi + T/2 * (vin - im(p) + outPrev)
        // Predictor: linearised magnetisation at the previous flux (exact for small signals)
        double im, dim;
        magnetise (psi, im, dim);
        const double gp0 = 1.0 + hT * dim;
        double p = psi + hT * (vin - im + outPrev) / gp0;
        // Newton refinement only where the core is actually non-linear
        if (std::abs (p) * invPsiSat > 0.08)
        {
            for (int it = 0; it < 3; ++it)
            {
                magnetise (p, im, dim);
                const double g = p - psi - hT * (vin - im + outPrev);
                const double step = g / (1.0 + hT * dim);
                p -= step;
                if (std::abs (step) < 1.0e-12) break;
            }
        }
        magnetise (p, im, dim);
        const double out = vin - im;
        psi = p;
        outPrev = out;
        return useHf ? hf.lowpass (out) : out;
    }

    double getFlux() const noexcept { return psi; }

private:
    inline void magnetise (double p, double& im, double& dim) const noexcept
    {
        const double u = clampv (p * invPsiSat, -6.0, 6.0);
        const double u2 = u * u;
        // sinh(u) truncated: u + s*(u^3/6 + u^5/120 + u^7/5040)
        const double nl = u2 * (1.0 / 6.0 + u2 * (1.0 / 120.0 + u2 * (1.0 / 5040.0)));
        const double dnl = u2 * (0.5 + u2 * (1.0 / 24.0 + u2 * (1.0 / 720.0)));
        im = kLin * spec.psiSat * (u + sat * u * nl);
        dim = kLin * (1.0 + sat * dnl);
    }

    void update() noexcept
    {
        hT = 0.5 * T;
        kLin = kTwoPi * spec.lfCorner;
        invPsiSat = 1.0 / std::max (1.0e-9, spec.psiSat);
        sat = spec.satAmount;
        useHf = spec.hfFreq < 0.45 * fs;
        hf.set (std::min (spec.hfFreq, 0.45 * fs), spec.hfQ, fs);
    }

    TransformerSpec spec {};
    Svf hf;
    double fs = 48000.0, T = 1.0 / 48000.0, hT = 0.5 / 48000.0;
    double kLin = 0.0, invPsiSat = 1.0, sat = 1.0;
    double psi = 0.0, outPrev = 0.0;
    bool useHf = true;
};

} // namespace v76
