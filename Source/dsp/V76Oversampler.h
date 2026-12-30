// V76 Vintage Channel Strip - polyphase half-band FIR oversampling (1x..16x)
// Linear phase. Each 2x stage uses a Kaiser-windowed half-band FIR in
// polyphase form (one branch is a pure delay). The total latency is padded to
// an integer number of base-rate samples so the dry path can be aligned
// exactly for phase-coherent wet/dry mixing.
#pragma once

#include "V76Filters.h"

namespace v76
{
namespace detail
{
    // symmetric FIR branch: sum_k t[k] * (x[k] + x[c-k]), k = 0 .. half-1
    inline double symmetricDot (const double* t, const double* x, int c, int half) noexcept
    {
        double a0 = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
        int k = 0;
        for (; k + 3 < half; k += 4)
        {
            a0 += t[k]     * (x[k]     + x[c - k]);
            a1 += t[k + 1] * (x[k + 1] + x[c - k - 1]);
            a2 += t[k + 2] * (x[k + 2] + x[c - k - 2]);
            a3 += t[k + 3] * (x[k + 3] + x[c - k - 3]);
        }
        for (; k < half; ++k) a0 += t[k] * (x[k] + x[c - k]);
        return (a0 + a1) + (a2 + a3);
    }

    inline double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        const double q = x * x * 0.25;
        for (int k = 1; k < 64; ++k)
        {
            term *= q / ((double) k * (double) k);
            sum += term;
            if (term < sum * 1.0e-17) break;
        }
        return sum;
    }

    // Number of taps for a half-band FIR (form 4m+3) meeting attenuation/transition
    inline int halfbandLength (double attenDb, double transition) noexcept
    {
        int n = (int) std::ceil ((attenDb - 7.95) / (14.36 * transition)) + 1;
        while ((n - 3) % 4 != 0) ++n;
        return std::max (7, n);
    }

    inline std::vector<double> designHalfband (int numTaps, double attenDb)
    {
        const int c = (numTaps - 1) / 2;
        const double beta = attenDb > 50.0 ? 0.1102 * (attenDb - 8.7)
                                           : 0.5842 * std::pow (attenDb - 21.0, 0.4) + 0.07886 * (attenDb - 21.0);
        const double i0b = besselI0 (beta);
        std::vector<double> h ((size_t) numTaps, 0.0);
        double oddSum = 0.0;
        for (int i = 0; i < numTaps; ++i)
        {
            const int n = i - c;
            if (n == 0) { h[(size_t) i] = 0.5; continue; }
            if (n % 2 == 0) { h[(size_t) i] = 0.0; continue; }
            const double r = 2.0 * i / (double) (numTaps - 1) - 1.0;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
            h[(size_t) i] = std::sin (kPi * n * 0.5) / (kPi * n) * w;
            oddSum += h[(size_t) i];
        }
        // exact DC gain of 1 while keeping the half-band property
        for (int i = 0; i < numTaps; ++i)
            if ((i - c) % 2 != 0) h[(size_t) i] *= 0.5 / oddSum;
        return h;
    }
} // namespace detail

//==============================================================================
class HalfbandUp
{
public:
    void init (const std::vector<double>& h)
    {
        const int n = (int) h.size();
        c = (n - 1) / 2;
        taps.clear();
        for (int i = 0; i < n; i += 2) taps.push_back (2.0 * h[(size_t) i]);
        len = c + 1;
        hist.assign ((size_t) (2 * len), 0.0);
        pos = 0;
        delayIdx = (c - 1) / 2;
    }
    void reset() noexcept { std::fill (hist.begin(), hist.end(), 0.0); pos = 0; }
    int centre() const noexcept { return c; }

    inline void process (double x, double& y0, double& y1) noexcept
    {
        pos = (pos == 0 ? len : pos) - 1;
        hist[(size_t) pos] = x;
        hist[(size_t) (pos + len)] = x;
        const double* hp = hist.data() + pos;
        y0 = detail::symmetricDot (taps.data(), hp, c, (c + 1) / 2);
        y1 = hp[delayIdx];
    }

private:
    std::vector<double> taps, hist;
    int c = 0, len = 1, pos = 0, delayIdx = 0;
};

class HalfbandDown
{
public:
    void init (const std::vector<double>& h)
    {
        const int n = (int) h.size();
        c = (n - 1) / 2;
        taps.clear();
        for (int i = 0; i < n; i += 2) taps.push_back (h[(size_t) i]);
        eLen = c + 1;
        oLen = (c + 1) / 2 + 1;
        ehist.assign ((size_t) (2 * eLen), 0.0);
        ohist.assign ((size_t) (2 * oLen), 0.0);
        epos = opos = 0;
        oddIdx = (c + 1) / 2 - 1;
    }
    void reset() noexcept
    {
        std::fill (ehist.begin(), ehist.end(), 0.0);
        std::fill (ohist.begin(), ohist.end(), 0.0);
        epos = opos = 0;
    }

    inline double process (double even, double odd) noexcept
    {
        epos = (epos == 0 ? eLen : epos) - 1;
        ehist[(size_t) epos] = even;
        ehist[(size_t) (epos + eLen)] = even;
        const double* hp = ehist.data() + epos;
        double acc = detail::symmetricDot (taps.data(), hp, c, (c + 1) / 2);
        acc += 0.5 * ohist[(size_t) (opos + oddIdx)];
        opos = (opos == 0 ? oLen : opos) - 1;
        ohist[(size_t) opos] = odd;
        ohist[(size_t) (opos + oLen)] = odd;
        return acc;
    }

private:
    std::vector<double> taps, ehist, ohist;
    int c = 0, eLen = 1, oLen = 1, epos = 0, opos = 0, oddIdx = 0;
};

//==============================================================================
class Oversampler
{
public:
    static constexpr int kMaxStages = 4; // 16x

    void prepare (int maxBaseBlockSize)
    {
        maxBlock = std::max (1, maxBaseBlockSize);
        for (int s = 0; s < kMaxStages; ++s)
        {
            const double fp = 0.2268 / (double) (1 << s); // 20 kHz @ 44.1 kHz, normalised to stage high rate
            const double transition = 0.5 - 2.0 * fp;
            const double atten = (s == 0 ? 100.0 : 90.0);
            const auto h = detail::designHalfband (detail::halfbandLength (atten, transition), atten);
            ups[(size_t) s].init (h);
            downs[(size_t) s].init (h);
            centres[(size_t) s] = (int) (h.size() - 1) / 2;
        }
        bufA.assign ((size_t) (maxBlock << kMaxStages), 0.0);
        bufB.assign ((size_t) (maxBlock << kMaxStages), 0.0);
        padLine.prepare (1 << kMaxStages);
        setNumStages (numStages);
    }

    void setNumStages (int n) noexcept
    {
        numStages = clampv (n, 0, kMaxStages);
        // latency in top-rate samples
        long topLatency = 0;
        for (int s = 0; s < numStages; ++s)
            topLatency += (long) centres[(size_t) s] * (1L << (numStages - s));
        const long factor = 1L << numStages;
        const long pad = (factor - (topLatency % factor)) % factor;
        padLine.setDelay ((int) pad);
        latencyBase = (int) ((topLatency + pad) / factor);
        reset();
    }

    void reset() noexcept
    {
        for (auto& u : ups) u.reset();
        for (auto& d : downs) d.reset();
        padLine.reset();
    }

    int getNumStages() const noexcept { return numStages; }
    int getFactor() const noexcept { return 1 << numStages; }
    int getLatencySamples() const noexcept { return latencyBase; }
    int getMaxBlock() const noexcept { return maxBlock; }

    // Returns a pointer to n * factor samples at the oversampled rate.
    double* upsample (const double* in, int n) noexcept
    {
        double* src = bufA.data();
        double* dst = bufB.data();
        std::copy (in, in + n, src);
        int len = n;
        for (int s = 0; s < numStages; ++s)
        {
            auto& u = ups[(size_t) s];
            for (int i = 0; i < len; ++i)
                u.process (src[i], dst[2 * i], dst[2 * i + 1]);
            len *= 2;
            std::swap (src, dst);
        }
        return src;
    }

    // Reads n * factor samples (may be modified in place) and writes n samples.
    void downsample (double* top, double* out, int n) noexcept
    {
        int len = n << numStages;
        if (numStages > 0)
            for (int i = 0; i < len; ++i) top[i] = padLine.process (top[i]);
        for (int s = numStages - 1; s >= 0; --s)
        {
            auto& d = downs[(size_t) s];
            const int half = len / 2;
            for (int i = 0; i < half; ++i)
                top[i] = d.process (top[2 * i], top[2 * i + 1]); // in-place safe (write index <= read index)
            len = half;
        }
        std::copy (top, top + n, out);
    }

private:
    std::array<HalfbandUp, kMaxStages> ups;
    std::array<HalfbandDown, kMaxStages> downs;
    std::array<int, kMaxStages> centres {};
    std::vector<double> bufA, bufB;
    DelayLine padLine;
    int numStages = 0, maxBlock = 512, latencyBase = 0;
};

} // namespace v76
