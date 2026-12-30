// V76 Vintage Channel Strip - linear filter building blocks
// Topology-preserving-transform (trapezoidal) filters: numerically robust at
// very high oversampled rates (up to 3 MHz) where direct-form biquads fail.
#pragma once

#include "V76Utils.h"

namespace v76
{
inline double prewarp (double fc, double fs) noexcept
{
    return std::tan (kPi * clampv (fc, 1.0e-3, 0.49 * fs) / fs);
}

//==============================================================================
// One-pole TPT low/high-pass
//==============================================================================
class OnePole
{
public:
    void setCutoff (double fc, double fs) noexcept
    {
        const double g = prewarp (fc, fs);
        G = g / (1.0 + g);
    }
    void reset (double v = 0.0) noexcept { s = v; }
    inline double lp (double x) noexcept
    {
        const double v = (x - s) * G;
        const double y = v + s;
        s = y + v;
        return y;
    }
    inline double hp (double x) noexcept { return x - lp (x); }
    double state() const noexcept { return s; }

private:
    double G = 0.0, s = 0.0;
};

//==============================================================================
// State-variable filter (Simper / Zavalishin), trapezoidal integration
//==============================================================================
class Svf
{
public:
    void set (double fc, double q, double fs) noexcept
    {
        g = prewarp (fc, fs);
        k = 1.0 / std::max (0.05, q);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0; }

    inline double lowpass (double v0) noexcept
    {
        double v1, v2;
        tick (v0, v1, v2);
        return v2;
    }
    inline double highpass (double v0) noexcept
    {
        double v1, v2;
        tick (v0, v1, v2);
        return v0 - k * v1 - v2;
    }
    inline double bandpass (double v0) noexcept
    {
        double v1, v2;
        tick (v0, v1, v2);
        return v1;
    }

private:
    inline void tick (double v0, double& v1, double& v2) noexcept
    {
        const double v3 = v0 - ic2;
        v1 = a1 * ic1 + a2 * v3;
        v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
    }

    double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
};

//==============================================================================
// Shelving SVF with an affine "instantaneous response" query.
// y = instGain() * x + instOffset() for the current sample, before commit().
// This is what lets the EQ sit *inside* the zero-delay feedback loop of the
// output tube stage, as in the original feedback-style 610 equaliser.
//==============================================================================
class ShelfSvf
{
public:
    enum class Type { low, high };

    void set (Type t, double fc, double q, double gainDb, double fs) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = prewarp (fc, fs);
        k = 1.0 / std::max (0.05, q);
        if (t == Type::low)
        {
            g = w / std::sqrt (A);
            m0 = 1.0; m1 = k * (A - 1.0); m2 = A * A - 1.0;
        }
        else
        {
            g = w * std::sqrt (A);
            m0 = A * A; m1 = k * (1.0 - A) * A; m2 = 1.0 - A * A;
        }
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        inst = m0 + m1 * a2 + m2 * a3;
    }
    void reset() noexcept { ic1 = ic2 = 0.0; }

    inline double instGain() const noexcept { return inst; }
    inline double instOffset() const noexcept
    {
        return m1 * (a1 * ic1 - a2 * ic2) + m2 * (ic2 + a2 * ic1 - a3 * ic2);
    }
    inline double process (double v0) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return m0 * v0 + m1 * v1 + m2 * v2;
    }

private:
    double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, inst = 1;
    double ic1 = 0, ic2 = 0;
};

//==============================================================================
// Integer delay line (latency compensation of the dry path)
//==============================================================================
class DelayLine
{
public:
    void prepare (int maxDelay)
    {
        buf.assign ((size_t) std::max (1, maxDelay + 1), 0.0);
        w = 0;
    }
    void setDelay (int d) noexcept { delay = clampv (d, 0, (int) buf.size() - 1); }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0); }
    inline double process (double x) noexcept
    {
        if (delay == 0) return x;
        const int n = (int) buf.size();
        buf[(size_t) w] = x;
        int r = w - delay;
        if (r < 0) r += n;
        const double y = buf[(size_t) r];
        if (++w >= n) w = 0;
        return y;
    }

private:
    std::vector<double> buf;
    int w = 0, delay = 0;
};

} // namespace v76
