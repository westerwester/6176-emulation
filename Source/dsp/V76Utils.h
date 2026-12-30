// V76 Vintage Channel Strip - DSP utilities
// Framework-independent C++17. All internal processing is 64-bit (double).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace v76
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline double dbToGain (double db) noexcept { return std::pow (10.0, db * 0.05); }
inline double gainToDb (double g, double floorDb = -150.0) noexcept
{
    return g > 1.0e-30 ? std::max (floorDb, 20.0 * std::log10 (g)) : floorDb;
}

template <typename T>
inline T clampv (T v, T lo, T hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

//==============================================================================
// Analog level reference.
// A digital sine of -18 dBFS peak corresponds to +4 dBu RMS (0 VU) on the
// virtual analog line. Every analog block works in volts on that scale, so
// saturation thresholds are expressed in physical units (volts, dBu).
//==============================================================================
struct AnalogRef
{
    static double dbuToVrms (double dbu) noexcept { return 0.7745966692414834 * dbToGain (dbu); }
    static double dbuToVpk (double dbu) noexcept { return dbuToVrms (dbu) * 1.4142135623730951; }
    // volts (peak) on the analog line per digital unit
    static double voltsPerUnit() noexcept
    {
        static const double v = dbuToVpk (4.0) / dbToGain (-18.0);
        return v;
    }
    // dBu of a sine whose digital peak level is given in dBFS
    static constexpr double dbfsToDbu (double dbfs) noexcept { return dbfs + 22.0; }
};

//==============================================================================
// Linear ramp smoother (used for zipper-free parameter changes)
//==============================================================================
class LinearSmoother
{
public:
    void setRampLength (int samples) noexcept { rampLen = std::max (1, samples); }
    void setImmediate (double v) noexcept { current = target = v; remaining = 0; }
    void setTarget (double t) noexcept
    {
        if (std::abs (t - target) <= 0.0) return; // exact: unchanged target
        target = t;
        remaining = rampLen;
        step = (target - current) / (double) rampLen;
    }
    inline double next() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0) current = target;
        }
        return current;
    }
    double getCurrent() const noexcept { return current; }
    double getTarget() const noexcept { return target; }
    bool isSmoothing() const noexcept { return remaining > 0; }

private:
    double current = 0.0, target = 0.0, step = 0.0;
    int remaining = 0, rampLen = 1;
};

//==============================================================================
// Small deterministic PRNG (xorshift64*) with approximately Gaussian output.
//==============================================================================
class Noise
{
public:
    explicit Noise (uint64_t s = 0x9E3779B97F4A7C15ull) : state (s != 0 ? s : 1) {}
    void seed (uint64_t s) noexcept { state = s != 0 ? s : 1; }
    inline double uniform() noexcept // [-1, 1)
    {
        state ^= state >> 12; state ^= state << 25; state ^= state >> 27;
        const uint64_t r = state * 0x2545F4914F6CDD1Dull;
        return (double) (r >> 11) * (2.0 / 9007199254740992.0) - 1.0;
    }
    // sum of 4 uniforms: unit variance, Gaussian-like, cheap
    inline double gaussian() noexcept
    {
        return (uniform() + uniform() + uniform() + uniform()) * 0.8660254037844386;
    }

private:
    uint64_t state;
};

//==============================================================================
// Per-unit component tolerance: real hardware channels are never identical.
// Deterministic so that renders are repeatable.
//==============================================================================
struct Tolerance
{
    double tubeMu = 1.0, tubeKg1 = 1.0, xfmrSat = 1.0, fetEps = 1.0, fetK = 1.0, biasShift = 0.0;

    static Tolerance forChannel (int channel) noexcept
    {
        Tolerance t;
        if (channel <= 0) return t; // channel 0 is the nominal unit
        Noise n ((uint64_t) 0xA5A5F00D + (uint64_t) channel * (uint64_t) 7919);
        t.tubeMu = 1.0 + 0.020 * n.uniform();
        t.tubeKg1 = 1.0 + 0.040 * n.uniform();
        t.xfmrSat = 1.0 + 0.050 * n.uniform();
        t.fetEps = 1.0 + 0.100 * n.uniform();
        t.fetK = 1.0 + 0.030 * n.uniform();
        t.biasShift = 0.010 * n.uniform();
        return t;
    }
};

} // namespace v76
