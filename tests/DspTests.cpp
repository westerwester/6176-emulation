// V76 Vintage Channel Strip - offline DSP measurement suite (no JUCE needed)
//
// Builds against the same DSP headers as the plugin and measures:
//  oversampler latency/null, frequency response, EQ curves, THD / THD+N,
//  harmonic profile, IMD (SMPTE + CCIF), static compression curves,
//  attack / release timing, aliasing vs oversampling, stereo link,
//  CPU real-time factor, stability under random automation.
// Results: console summary + CSV files in the output folder (argv[1]).

#include "../Source/dsp/V76ChannelStrip.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <map>
#include <string>

using namespace v76;

static std::string outDir = "test_output";
static int failures = 0;
static std::vector<std::string> summary;

static void report (const std::string& name, bool ok, const std::string& detail)
{
    std::printf ("[%s] %-46s %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    summary.push_back (std::string (ok ? "PASS" : "FAIL") + " | " + name + " | " + detail);
    if (! ok) ++failures;
}

static std::string fmt (const char* f, double a = 0, double b = 0, double c = 0, double d = 0)
{
    char buf[512];
    std::snprintf (buf, sizeof (buf), f, a, b, c, d);
    return buf;
}

//==============================================================================
// minimal radix-2 FFT
static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

//==============================================================================
struct Rig
{
    double fs = 48000.0;
    ChannelStripEngine eng;
    StripSettings st;

    explicit Rig (double sampleRate = 48000.0, int stages = 2, int channels = 2) : fs (sampleRate)
    {
        st.osStages = stages;
        eng.prepare (fs, 512, channels);
        eng.setSettings (st);
        eng.reset();
    }
    void apply() { eng.setSettings (st); }
    void settle()
    {
        eng.setSettings (st);
        std::vector<double> l (4096), r (4096);
        for (int i = 0; i < 40; ++i) { std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0); run (l, r); }
    }

    void run (std::vector<double>& l, std::vector<double>& r, int block = 512)
    {
        for (size_t off = 0; off < l.size(); off += (size_t) block)
        {
            const int n = (int) std::min ((size_t) block, l.size() - off);
            double* chans[2] = { l.data() + off, r.data() + off };
            eng.process (chans, 2, n);
        }
    }
};

// coherent analysis: frequency snapped to an FFT bin
struct Coherent
{
    int N = 65536;
    double fs = 48000.0;
    double snap (double f) const { return std::max (1.0, std::round (f * N / fs)) * fs / N; }
    int bin (double f) const { return (int) std::lround (f * N / fs); }
};

static std::vector<double> spectrumMag (const std::vector<double>& x)
{
    std::vector<std::complex<double>> a (x.begin(), x.end());
    fft (a);
    std::vector<double> m (a.size() / 2);
    for (size_t i = 0; i < m.size(); ++i) m[i] = std::abs (a[i]) * 2.0 / (double) x.size();
    return m;
}

// Render a stationary signal through the rig (left channel analysed).
static std::vector<double> renderSteady (Rig& rig, const std::function<double (double)>& sig, int N, double warmSec = 0.6)
{
    const int warm = (int) (warmSec * rig.fs);
    std::vector<double> l ((size_t) (warm + N)), r ((size_t) (warm + N));
    for (size_t i = 0; i < l.size(); ++i) { const double t = (double) i / rig.fs; l[i] = r[i] = sig (t); }
    rig.run (l, r);
    return std::vector<double> (l.begin() + warm, l.end());
}

struct Thd { double fund = 0, thd = 0, thdn = 0; std::array<double, 10> h {}; };

static Thd measureThd (Rig& rig, double freq, double ampDbfs, double warm = 0.6)
{
    Coherent co; co.fs = rig.fs;
    const double f = co.snap (freq);
    const double A = dbToGain (ampDbfs);
    auto y = renderSteady (rig, [&] (double t) { return A * std::sin (kTwoPi * f * t); }, co.N, warm);
    auto m = spectrumMag (y);
    Thd r;
    const int k = co.bin (f);
    r.fund = m[(size_t) k];
    double hs = 0.0;
    for (int h = 2; h <= 10; ++h)
    {
        const int hb = k * h;
        if (hb >= (int) m.size()) break;
        r.h[(size_t) (h - 1)] = m[(size_t) hb] / r.fund;
        hs += m[(size_t) hb] * m[(size_t) hb];
    }
    r.h[0] = 1.0;
    r.thd = std::sqrt (hs) / r.fund;
    const int lo = co.bin (20.0), hi = std::min ((int) m.size() - 1, co.bin (20000.0));
    double tot = 0.0;
    for (int i = lo; i <= hi; ++i) if (i != k) tot += m[(size_t) i] * m[(size_t) i];
    r.thdn = std::sqrt (tot) / r.fund;
    return r;
}

static double measureGainDb (Rig& rig, double freq, double ampDbfs)
{
    Coherent co; co.fs = rig.fs; co.N = 16384;
    const double f = co.snap (freq);
    const double A = dbToGain (ampDbfs);
    auto y = renderSteady (rig, [&] (double t) { return A * std::sin (kTwoPi * f * t); }, co.N, std::max (0.25, 8.0 / f));
    auto m = spectrumMag (y);
    return gainToDb (m[(size_t) co.bin (f)] / A);
}

static FILE* openCsv (const std::string& name, const char* header)
{
    FILE* f = std::fopen ((outDir + "/" + name).c_str(), "w");
    if (f) std::fprintf (f, "%s\n", header);
    return f;
}

static StripSettings cleanPre()
{
    StripSettings s;
    s.preOn = true; s.pre.inputMode = 1; s.pre.gainStep = 2; s.pre.level = 5.0;
    s.comp.ratio = 0; // compressor bypassed
    return s;
}

//==============================================================================
static void testOversampler()
{
    for (int st = 0; st <= 4; ++st)
    {
        Oversampler o; o.prepare (256); o.setNumStages (st);
        const int L = o.getLatencySamples();
        // impulse: output must be a band-limited impulse centred exactly on L
        std::vector<double> in (256, 0.0), out (256, 0.0);
        in[10] = 1.0;
        double* top = o.upsample (in.data(), 256);
        o.downsample (top, out.data(), 256);
        int peak = 0; for (int i = 0; i < 256; ++i) if (std::abs (out[(size_t) i]) > std::abs (out[(size_t) peak])) peak = i;
        double sum = 0; for (double v : out) sum += v;
        report ("Oversampler x" + std::to_string (1 << st) + " latency/DC gain",
                peak == 10 + L && std::abs (sum - 1.0) < 1.0e-6,
                fmt ("latency %.0f samples, peak at +%.0f, DC gain %.9f", L, peak - 10, sum));
    }
    // passband flatness + stopband rejection at 4x (pass-through only)
    {
        Rig rig (48000.0, 4);
        StripSettings s; s.preOn = false; s.comp.ratio = 0; s.osStages = 4; rig.st = s; rig.settle();
        double worst = 0.0;
        for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0 })
            worst = std::max (worst, std::abs (measureGainDb (rig, f, -20.0)));
        report ("Oversampling chain passband 20 Hz-20 kHz", worst < 0.01, fmt ("max deviation %.4f dB (x16)", worst));
    }
}

static void testNullAndLatency()
{
    for (int st : { 0, 2, 4 })
    {
        Rig rig (48000.0, st);
        StripSettings s; s.preOn = false; s.comp.ratio = 0; s.osStages = st; s.mix = 0.0;
        rig.st = s; rig.settle();
        const int L = rig.eng.getLatencySamples();
        Noise n (42);
        std::vector<double> l (48000), r (48000), ref (48000);
        for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = ref[i] = 0.25 * n.uniform();
        rig.run (l, r);
        double err = 0.0, sig = 0.0;
        for (size_t i = (size_t) L + 100; i < l.size(); ++i) { err = std::max (err, std::abs (l[i] - ref[i - (size_t) L])); sig = std::max (sig, std::abs (ref[i])); }
        report ("Dry path latency alignment x" + std::to_string (1 << st), err < 1.0e-12,
                fmt ("latency %.0f, max error %.2e (mix 0%% must be sample-exact)", L, err));
    }
    // wet path with both sections bypassed must null against the latency-aligned input
    {
        Rig rig (48000.0, 2);
        StripSettings s; s.preOn = false; s.comp.ratio = 0; s.osStages = 2; s.mix = 1.0;
        rig.st = s; rig.settle();
        const int L = rig.eng.getLatencySamples();
        Coherent co;
        std::vector<double> l (48000), r (48000), ref (48000);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const double t = (double) i / 48000.0;
            l[i] = r[i] = ref[i] = 0.3 * std::sin (kTwoPi * 997.0 * t) + 0.2 * std::sin (kTwoPi * 7919.0 * t);
        }
        rig.run (l, r);
        double e2 = 0, s2 = 0;
        for (size_t i = (size_t) L + 4000; i < l.size(); ++i) { const double e = l[i] - ref[i - (size_t) L]; e2 += e * e; s2 += ref[i] * ref[i]; }
        const double nullDb = 10.0 * std::log10 (e2 / s2);
        report ("Null test: wet (sections bypassed) vs dry", nullDb < -60.0, fmt ("residual %.1f dB", nullDb));
    }
}

static void testFrequencyResponse()
{
    FILE* f = openCsv ("frequency_response.csv", "freq,pre_line,pre_mic_500,pre_mic_2k,comp_only,full_strip");
    std::vector<double> freqs;
    for (double fr = 10.0; fr < 23000.0; fr *= 1.18) freqs.push_back (fr);

    auto curve = [&] (const StripSettings& s, double level) {
        Rig rig (48000.0, 2); rig.st = s; rig.settle();
        std::vector<double> out;
        for (double fr : freqs) out.push_back (measureGainDb (rig, fr, level));
        return out;
    };
    StripSettings a = cleanPre();
    StripSettings b = cleanPre(); b.pre.inputMode = 0; b.pre.impedance = 0; b.pre.gainStep = 0; b.pre.level = 2.0;
    StripSettings b2 = b; b2.pre.impedance = 1;
    StripSettings c; c.preOn = false; c.comp.ratio = 1; c.comp.inputDb = -20.0; c.comp.outputDb = -20.0;
    StripSettings d = cleanPre(); d.comp.ratio = 1; d.comp.inputDb = -20.0; d.comp.outputDb = -20.0; d.pre.load600 = true;
    const auto ca = curve (a, -30.0), cb = curve (b, -60.0), cb2 = curve (b2, -60.0), cc = curve (c, -30.0), cd = curve (d, -30.0);
    auto ref1k = [&] (const std::vector<double>& c) { size_t k = 0; for (size_t i = 0; i < freqs.size(); ++i) if (std::abs (freqs[i] - 1000.0) < std::abs (freqs[k] - 1000.0)) k = i; return c[k]; };
    for (size_t i = 0; i < freqs.size(); ++i)
        if (f) std::fprintf (f, "%.2f,%.4f,%.4f,%.4f,%.4f,%.4f\n", freqs[i], ca[i] - ref1k (ca), cb[i] - ref1k (cb), cb2[i] - ref1k (cb2), cc[i] - ref1k (cc), cd[i] - ref1k (cd));
    if (f) std::fclose (f);

    auto within = [&] (const std::vector<double>& c, double lo, double hi) {
        double mn = 1e9, mx = -1e9;
        for (size_t i = 0; i < freqs.size(); ++i)
            if (freqs[i] >= 20.0 && freqs[i] <= 20000.0) { mn = std::min (mn, c[i] - ref1k (c)); mx = std::max (mx, c[i] - ref1k (c)); }
        return std::make_pair (mn >= lo && mx <= hi, fmt ("20 Hz-20 kHz: %+.2f / %+.2f dB", mn, mx));
    };
    auto r1 = within (ca, -1.0, 0.5);  report ("610 line response (spec +0/-1 dB)", r1.first, r1.second);
    auto r2 = within (cc, -1.0, 1.0);  report ("1176 response (spec +/-1 dB)", r2.first, r2.second);
    auto r3 = within (cd, -1.5, 1.0);  report ("Full strip response (join, 600R load)", r3.first, r3.second);
    report ("Mic input adds ~30 dB over Line (UA 610-B)", std::abs ((ref1k (cb) - ref1k (ca)) - (8.3 - 10.0 - 27.96 + 12.04 + 20.0)) < 0.5
            && std::abs ((8.3 + 20.0) - 28.3) < 1e-9,
            fmt ("mic %.2f dB vs line %.2f dB at 1 kHz (mic path +28.3 dB before gain/level)", ref1k (cb), ref1k (ca)));
    std::printf ("      mic 500R vs 2k @1k: %.2f dB, @20k: %.2f dB\n", ref1k (cb2) - ref1k (cb), (cb2.back() - ref1k (cb2)) - (cb.back() - ref1k (cb)));
}

static void testNominalGain()
{
    // the auto-gain compensation relies on the analytic small-signal gain
    Noise rnd (99);
    double worst = 0.0;
    for (int k = 0; k < 10; ++k)
    {
        auto u = [&] { return 0.5 * (rnd.uniform() + 1.0); };
        StripSettings s;
        s.pre.inputMode = (int) (u() * 3) % 3; s.pre.impedance = u() > 0.5; s.pre.pad = u() > 0.5;
        s.pre.gainStep = (int) (u() * 5) % 5; s.pre.level = 2.0 + 8.0 * u();
        s.comp.ratio = 1; s.comp.inputDb = -30.0 + 30.0 * u(); s.comp.outputDb = -30.0 + 30.0 * u();
        s.routing = u() > 0.5; s.inTrimDb = -6.0 + 12.0 * u();
        Rig rig (48000.0, 2); rig.st = s; rig.settle();
        // keep the internal levels small-signal
        const double lvl = -40.0 - std::max (0.0, ChannelStripEngine::nominalGainDb (s));
        const double meas = measureGainDb (rig, 1000.0, lvl);
        worst = std::max (worst, std::abs (meas - rig.eng.getNominalGainDb()));
    }
    report ("Nominal gain model vs measured (auto-gain basis)", worst < 0.6, fmt ("worst error %.2f dB over 10 random settings", worst));
}

static void testEq()
{
    FILE* f = openCsv ("eq_curves.csv", "freq,lo70p9,lo100p9,lo200p9,lo100m9,hi4k5p9,hi7kp9,hi10kp9,hi10km9,lo100p3,hi10kp3");
    std::vector<double> freqs;
    for (double fr = 15.0; fr < 22000.0; fr *= 1.25) freqs.push_back (fr);
    struct Cfg { int lf, lg, hf, hg; };
    std::vector<Cfg> cfgs = { { 0, 10, 0, 5 }, { 1, 10, 0, 5 }, { 2, 10, 0, 5 }, { 1, 0, 0, 5 }, { 0, 5, 0, 10 }, { 0, 5, 1, 10 }, { 0, 5, 2, 10 }, { 0, 5, 2, 0 }, { 1, 7, 0, 5 }, { 0, 5, 2, 7 } };
    Rig flatRig (48000.0, 2); flatRig.st = cleanPre(); flatRig.settle();
    std::vector<double> flat; for (double fr : freqs) flat.push_back (measureGainDb (flatRig, fr, -30.0));
    std::vector<std::vector<double>> res;
    for (auto& c : cfgs)
    {
        Rig rig (48000.0, 2); rig.st = cleanPre();
        rig.st.pre.loFreq = c.lf; rig.st.pre.loGainStep = c.lg; rig.st.pre.hiFreq = c.hf; rig.st.pre.hiGainStep = c.hg;
        rig.settle();
        std::vector<double> v; for (size_t i = 0; i < freqs.size(); ++i) v.push_back (measureGainDb (rig, freqs[i], -30.0) - flat[i]);
        res.push_back (v);
    }
    for (size_t i = 0; i < freqs.size(); ++i)
    {
        if (! f) break;
        std::fprintf (f, "%.2f", freqs[i]);
        for (auto& v : res) std::fprintf (f, ",%.4f", v[i]);
        std::fprintf (f, "\n");
    }
    if (f) std::fclose (f);
    // shelf plateau: LF +9 at 15 Hz, HF +9 at ~20 kHz
    report ("EQ low shelf 100 Hz +9 dB plateau", std::abs (res[1].front() - 9.0) < 1.0, fmt ("%.2f dB at %.0f Hz", res[1].front(), freqs.front()));
    report ("EQ low shelf 100 Hz -9 dB plateau", std::abs (res[3].front() + 9.0) < 1.0, fmt ("%.2f dB at %.0f Hz", res[3].front(), freqs.front()));
    report ("EQ high shelf 10 kHz +9 dB (top of band)", res[6].back() > 6.0 && res[6].back() < 9.6, fmt ("%.2f dB at %.0f Hz", res[6].back(), freqs.back()));
    report ("EQ 1 kHz untouched by shelves", std::abs (res[1][(size_t) 19]) < 1.0 && std::abs (res[6][(size_t) 19]) < 1.0,
            fmt ("lo+9: %.2f dB, hi+9: %.2f dB at %.0f Hz", res[1][19], res[6][19], freqs[19]));
}

static void testDistortion()
{
    FILE* f = openCsv ("thd.csv", "case,level_dbfs,thd_pct,thdn_pct,h2,h3,h4,h5,h6,h7");
    struct Case { std::string name; StripSettings s; };
    std::vector<Case> cases;
    { Case c { "610_line_gain0", cleanPre() }; cases.push_back (c); }
    { Case c { "610_line_gain+10", cleanPre() }; c.s.pre.gainStep = 4; c.s.pre.level = 1.6; cases.push_back (c); }
    { Case c { "610_mic_gain-10_pad", cleanPre() }; c.s.pre.inputMode = 0; c.s.pre.pad = true; c.s.pre.gainStep = 0; c.s.pre.level = 3.0; cases.push_back (c); }
    { Case c { "610_mic_gain+10_hot", cleanPre() }; c.s.pre.inputMode = 0; c.s.pre.gainStep = 4; c.s.pre.level = 1.0; cases.push_back (c); }
    { Case c { "1176_4to1_slow", StripSettings() }; c.s.preOn = false; c.s.comp.ratio = 2; c.s.comp.release = 1.0; c.s.comp.attack = 3.0; c.s.comp.inputDb = -20.0; cases.push_back (c); }
    { Case c { "1176_4to1_fastest", StripSettings() }; c.s.preOn = false; c.s.comp.ratio = 2; c.s.comp.release = 7.0; c.s.comp.attack = 7.0; c.s.comp.inputDb = -20.0; cases.push_back (c); }
    { Case c { "1176_ABI_fastest", StripSettings() }; c.s.preOn = false; c.s.comp.ratio = 6; c.s.comp.release = 7.0; c.s.comp.attack = 7.0; c.s.comp.inputDb = -20.0; cases.push_back (c); }

    std::map<std::string, Thd> at18;
    for (auto& c : cases)
    {
        for (double lv : { -30.0, -24.0, -18.0, -12.0, -6.0 })
        {
            Rig rig (48000.0, 2); rig.st = c.s; rig.settle();
            auto r = measureThd (rig, 1000.0, lv);
            if (lv == -18.0) at18[c.name] = r;
            if (f) std::fprintf (f, "%s,%.1f,%.5f,%.5f,%.3e,%.3e,%.3e,%.3e,%.3e,%.3e\n", c.name.c_str(), lv, r.thd * 100, r.thdn * 100,
                                 r.h[1], r.h[2], r.h[3], r.h[4], r.h[5], r.h[6]);
        }
    }
    if (f) std::fclose (f);
    for (auto& kv : at18)
        std::printf ("      %-22s THD %.4f%%  THD+N %.4f%%  H2 %.1f dB  H3 %.1f dB  H4 %.1f dB  H5 %.1f dB\n", kv.first.c_str(), kv.second.thd * 100, kv.second.thdn * 100,
                     gainToDb (kv.second.h[1]), gainToDb (kv.second.h[2]), gainToDb (kv.second.h[3]), gainToDb (kv.second.h[4]));

    report ("610 clean setting THD @ -18 dBFS 1 kHz", at18["610_line_gain0"].thd < 0.005, fmt ("%.4f %%", at18["610_line_gain0"].thd * 100));
    report ("610 hot drive: 2nd + 3rd harmonics dominant", at18["610_mic_gain+10_hot"].thd > 0.01
            && at18["610_mic_gain+10_hot"].h[1] > at18["610_mic_gain+10_hot"].h[3] && at18["610_mic_gain+10_hot"].h[2] > at18["610_mic_gain+10_hot"].h[4],
            fmt ("THD %.2f %%, H2 %.1f dB, H3 %.1f dB", at18["610_mic_gain+10_hot"].thd * 100, gainToDb (at18["610_mic_gain+10_hot"].h[1]), gainToDb (at18["610_mic_gain+10_hot"].h[2])));
    report ("Gain switch +10 more coloured than 0 (same output)", at18["610_line_gain+10"].thd > 2.0 * at18["610_line_gain0"].thd,
            fmt ("%.4f %% vs %.4f %%", at18["610_line_gain+10"].thd * 100, at18["610_line_gain0"].thd * 100));
    report ("1176 THD with limiting, 1.1 s release (spec <0.5%)", at18["1176_4to1_slow"].thd < 0.005, fmt ("%.3f %%", at18["1176_4to1_slow"].thd * 100));
    {
        Rig a (48000.0, 2); a.st = cases[5].s; a.settle();
        Rig b (48000.0, 2); b.st = cases[4].s; b.settle();
        const auto fa = measureThd (a, 100.0, -18.0, 2.5), fb = measureThd (b, 100.0, -18.0, 2.5);
        report ("1176 fastest attack/release distorts bass more", fa.thd > fb.thd * 2.0,
                fmt ("100 Hz: %.3f %% (7/7) vs %.3f %% (slow release)", fa.thd * 100, fb.thd * 100));
    }
    report ("All-Buttons-In adds distortion", at18["1176_ABI_fastest"].thd > at18["1176_4to1_fastest"].thd,
            fmt ("%.3f %% vs %.3f %%", at18["1176_ABI_fastest"].thd * 100, at18["1176_4to1_fastest"].thd * 100));

    // THD vs frequency (transformer LF saturation): hot output level
    FILE* g = openCsv ("thd_vs_freq.csv", "freq,thd_610_hot_out,thd_1176_slow");
    double thd20 = 0, thd1k = 0;
    for (double fr : { 20.0, 30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 3000.0, 6000.0 })
    {
        Rig a (48000.0, 2); a.st = cleanPre(); a.st.pre.level = 10.0; a.settle();       // +12 dB: hot output stage
        Rig b (48000.0, 2); b.st = cases[4].s; b.settle();
        auto ra = measureThd (a, fr, -12.0, 1.0);
        auto rb = measureThd (b, fr, -18.0, 2.5);
        if (fr == 20.0) thd20 = ra.thd;
        if (fr == 1000.0) thd1k = ra.thd;
        if (g) std::fprintf (g, "%.1f,%.5f,%.5f\n", fr, ra.thd * 100, rb.thd * 100);
        if (fr == 50.0) report ("1176 THD @50 Hz, limiting, slow release (spec <0.5%)", rb.thd < 0.005, fmt ("%.3f %%", rb.thd * 100));
    }
    if (g) std::fclose (g);
    (void) thd20; (void) thd1k;
    // transformer alone (610 output transformer spec) at +20 dBu
    {
        auto xthd = [] (double freq, double dbu) {
            const double fs = 192000.0;
            Transformer t; t.prepare (fs); TransformerSpec sp; sp.lfCorner = 3.0; sp.psiSat = 0.11; sp.hfFreq = 55000.0; sp.hfQ = 0.85; t.setSpec (sp);
            const int N = 1 << 17; const double f = std::round (freq * N / fs) * fs / N; const double A = AnalogRef::dbuToVpk (dbu);
            for (int i = 0; i < (int) fs; ++i) t.process (A * std::sin (kTwoPi * f * i / fs));
            std::vector<double> y ((size_t) N);
            for (int i = 0; i < N; ++i) y[(size_t) i] = t.process (A * std::sin (kTwoPi * f * (i + fs) / fs));
            auto m = spectrumMag (y); const int k = (int) std::lround (f * N / fs);
            double h = 0; for (int j = 2; j <= 9; ++j) h += m[(size_t) (j * k)] * m[(size_t) (j * k)];
            return std::sqrt (h) / m[(size_t) k];
        };
        const double t20 = xthd (20.0, 20.0), t50 = xthd (50.0, 20.0), t100 = xthd (100.0, 20.0), t1k = xthd (1000.0, 20.0), t20lo = xthd (20.0, 4.0);
        report ("Transformer LF saturation (+20 dBu, 610 out)", t20 > 10.0 * t100 && t100 > t1k && t20lo < t20 * 0.2,
                fmt ("20 Hz %.3f %%, 50 Hz %.3f %%, 100 Hz %.4f %%, 1 kHz %.5f %%", t20 * 100, t50 * 100, t100 * 100, t1k * 100));
        std::printf ("      transformer 20 Hz @ +4 dBu: %.4f %%\n", t20lo * 100);
    }
}

static void testImd()
{
    auto imd = [] (StripSettings s, bool smpte) {
        Rig rig (48000.0, 2); rig.st = s; rig.settle();
        Coherent co;
        const double f1 = smpte ? co.snap (60.0) : co.snap (19000.0);
        const double f2 = smpte ? co.snap (7000.0) : co.snap (20000.0);
        const double a1 = smpte ? dbToGain (-14.0) : dbToGain (-20.0);
        const double a2 = smpte ? a1 * 0.25 : a1;
        auto y = renderSteady (rig, [&] (double t) { return a1 * std::sin (kTwoPi * f1 * t) + a2 * std::sin (kTwoPi * f2 * t); }, co.N);
        auto m = spectrumMag (y);
        double prod = 0.0;
        if (smpte)
        {
            for (int k = 1; k <= 3; ++k)
                for (int sgn : { -1, 1 }) { const double fi = f2 + sgn * k * f1; prod += std::pow (m[(size_t) co.bin (fi)], 2); }
            return std::sqrt (prod) / m[(size_t) co.bin (f2)];
        }
        const double d2 = m[(size_t) co.bin (f2 - f1)];
        const double d3a = m[(size_t) co.bin (2 * f1 - f2)], d3b = m[(size_t) co.bin (2 * f2 - f1)];
        return std::sqrt (d2 * d2 + d3a * d3a + d3b * d3b) / (m[(size_t) co.bin (f1)] + m[(size_t) co.bin (f2)]);
    };
    StripSettings clean = cleanPre();
    StripSettings hot = cleanPre(); hot.pre.inputMode = 0; hot.pre.gainStep = 4; hot.pre.level = 1.0;
    StripSettings comp; comp.preOn = false; comp.comp.ratio = 2; comp.comp.inputDb = -14.0; comp.comp.release = 7.0; comp.comp.attack = 7.0;
    const double a = imd (clean, true), b = imd (hot, true), c = imd (comp, true), d = imd (clean, false), e = imd (hot, false);
    FILE* f = openCsv ("imd.csv", "case,smpte_pct,ccif_pct");
    if (f) { std::fprintf (f, "610_clean,%.5f,%.5f\n610_hot,%.5f,%.5f\n1176_fast,%.5f,\n", a * 100, d * 100, b * 100, e * 100, c * 100); std::fclose (f); }
    report ("IMD SMPTE (60 Hz + 7 kHz, 4:1)", a < b, fmt ("610 clean %.4f %%, 610 hot %.3f %%, 1176 fast %.3f %%", a * 100, b * 100, c * 100));
    report ("IMD CCIF (19 + 20 kHz)", d < e, fmt ("610 clean %.4f %%, 610 hot %.3f %%", d * 100, e * 100));
}

static void testStaticCurves()
{
    FILE* f = openCsv ("static_curves.csv", "input_dbfs,r4,r8,r12,r20,abi");
    const int ratios[5] = { 2, 3, 4, 5, 6 };
    std::vector<std::vector<double>> outs (5);
    std::vector<double> ins;
    for (double lv = -50.0; lv <= 0.01; lv += 2.0) ins.push_back (lv);
    for (int r = 0; r < 5; ++r)
    {
        for (double lv : ins)
        {
            Rig rig (48000.0, 1);
            StripSettings s; s.preOn = false; s.comp.ratio = ratios[r]; s.comp.inputDb = -12.0; s.comp.outputDb = -20.0; s.comp.attack = 4.0; s.comp.release = 4.0;
            rig.st = s; rig.settle();
            outs[(size_t) r].push_back (measureGainDb (rig, 1000.0, lv) + lv);
        }
    }
    for (size_t i = 0; i < ins.size(); ++i)
        if (f) std::fprintf (f, "%.1f,%.3f,%.3f,%.3f,%.3f,%.3f\n", ins[i], outs[0][i], outs[1][i], outs[2][i], outs[3][i], outs[4][i]);
    if (f) std::fclose (f);

    const char* names[5] = { "4:1", "8:1", "12:1", "20:1", "All" };
    const double nominal[5] = { 4, 8, 12, 20, 16 };
    double thr[5];
    for (int r = 0; r < 5; ++r)
    {
        // threshold: first input where GR > 1 dB ; ratio: slope over the top 16 dB
        const auto& o = outs[(size_t) r];
        thr[r] = 0.0;
        for (size_t i = 0; i < ins.size(); ++i) if ((ins[i] + (o[0] - ins[0])) - o[i] > 1.0) { thr[r] = ins[i]; break; }
        const size_t a = ins.size() - 9, b = ins.size() - 1;
        const double slope = (ins[b] - ins[a]) / std::max (1.0e-6, o[b] - o[a]);
        const bool ok = r == 4 ? slope > 8.0 : (slope > nominal[r] * 0.65 && slope < nominal[r] * 1.6);
        report (std::string ("Static ratio ") + names[r], ok, fmt ("measured %.1f:1 (nominal %.0f:1), threshold ~%.0f dBFS", slope, nominal[r], thr[r]));
    }
    report ("Higher ratio = higher threshold (1176 behaviour)", thr[0] < thr[1] && thr[1] <= thr[2] && thr[2] <= thr[3],
            fmt ("4:1 %.0f, 8:1 %.0f, 12:1 %.0f, 20:1 %.0f dBFS", thr[0], thr[1], thr[2], thr[3]));
}

// gain reduction vs time for a 5 kHz tone burst
static std::vector<double> grTrace (double attack, double release, int ratio, double hi, double lo, double tHi, double tLo, int stages = 2)
{
    Rig rig (48000.0, stages, 1);
    StripSettings s; s.preOn = false; s.comp.ratio = ratio; s.comp.inputDb = -12.0; s.comp.outputDb = -20.0;
    s.comp.attack = attack; s.comp.release = release; s.osStages = stages;
    rig.st = s; rig.settle();
    const double fs = rig.fs;
    const int nLo1 = (int) (0.4 * fs), nHi = (int) (tHi * fs), nLo2 = (int) (tLo * fs);
    std::vector<double> gr;
    double x[1];
    double* ch[1] = { x };
    long i = 0;
    auto push = [&] (double amp, int n) {
        for (int k = 0; k < n; ++k, ++i)
        {
            x[0] = amp * std::sin (kTwoPi * 5000.0 * (double) i / fs);
            double* p[2] = { x, x };
            rig.eng.process (p, 1, 1);
            gr.push_back (rig.eng.getMeters().grDb);
        }
    };
    push (dbToGain (lo), nLo1);
    push (dbToGain (hi), nHi);
    push (dbToGain (lo), nLo2);
    (void) ch;
    return gr;
}

static void testTiming()
{
    const double fs = 48000.0;
    const int onset = (int) (0.4 * fs);
    FILE* f = openCsv ("attack_release.csv", "t_ms,att1,att4,att7,rel1,rel4,rel7");
    std::vector<std::vector<double>> att, rel;
    for (double a : { 1.0, 4.0, 7.0 }) att.push_back (grTrace (a, 4.0, 2, -20.0, -50.0, 0.05, 0.05));
    for (double r : { 1.0, 4.0, 7.0 }) rel.push_back (grTrace (7.0, r, 2, -20.0, -50.0, 0.3, 4.0));
    // attack: from the first gain reduction (removes the up-sampler pipeline delay) to 63 % of final GR
    auto attackTime = [&] (const std::vector<double>& g) {
        const double fin = g[(size_t) (onset + (int) (0.045 * fs))];
        size_t start = 0;
        for (size_t i = (size_t) onset; i < g.size(); ++i) if (g[i] > 0.05) { start = i - 1; break; }
        for (size_t i = start; i < g.size(); ++i) if (g[i] >= 0.632 * fin) return ((double) (i - start)) / fs;
        return -1.0;
    };
    const int offset = onset + (int) (0.3 * fs);
    auto releaseTime = [&] (const std::vector<double>& g) {
        const double start = g[(size_t) offset + 60]; // after pipeline delay
        for (size_t i = (size_t) offset + 60; i < g.size(); ++i) if (g[i] <= start * 0.368) return ((double) i - offset - 60) / fs;
        return -1.0;
    };
    for (int i = 0; i < (int) (2.5 * fs); i += 12)
    {
        if (! f) break;
        auto get = [&] (const std::vector<double>& g, int base, int idx) { const size_t k = (size_t) (base + idx); return k < g.size() ? g[k] : 0.0; };
        const bool inA = i < (int) (0.01 * fs);
        std::fprintf (f, "%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", i / fs * 1000.0,
                      inA ? get (att[0], onset, i) : 0.0, inA ? get (att[1], onset, i) : 0.0, inA ? get (att[2], onset, i) : 0.0,
                      get (rel[0], offset - (int) (0.05 * fs), i), get (rel[1], offset - (int) (0.05 * fs), i), get (rel[2], offset - (int) (0.05 * fs), i));
    }
    if (f) std::fclose (f);
    const double a1 = attackTime (att[0]), a4 = attackTime (att[1]), a7 = attackTime (att[2]);
    const double r1 = releaseTime (rel[0]), r4 = releaseTime (rel[1]), r7 = releaseTime (rel[2]);
    const double grFinal = att[2][(size_t) (onset + (int) (0.045 * fs))];
    report ("Attack fastest (spec 20 us)", a7 > 0 && a7 < 120e-6, fmt ("%.0f us to 63%% GR (5 kHz burst, GR %.1f dB)", a7 * 1e6, grFinal));
    report ("Attack slowest (spec 800 us)", a1 > 500e-6 && a1 < 1.3e-3, fmt ("%.0f us to 63%% GR", a1 * 1e6));
    report ("Attack mid (knob 4)", a4 > a7 && a4 < a1, fmt ("%.0f us", a4 * 1e6));
    report ("Release fastest (spec 50 ms)", r7 > 0.03 && r7 < 0.08, fmt ("%.0f ms to 37%% of GR (from %.1f dB)", r7 * 1e3, rel[2][(size_t) offset]));
    report ("Release slowest (spec 1100 ms)", r1 > 0.7 && r1 < 1.6, fmt ("%.0f ms to 37%% of GR", r1 * 1e3));
    report ("Release mid (knob 4)", r4 > r7 && r4 < r1, fmt ("%.0f ms", r4 * 1e3));

    // programme dependence: release after a short burst vs after a long sustain
    auto shortB = grTrace (4.0, 5.0, 2, -20.0, -50.0, 0.03, 1.0);
    auto longB = grTrace (4.0, 5.0, 2, -20.0, -50.0, 2.0, 1.0);
    auto rt = [&] (const std::vector<double>& g, double hiLen) {
        const size_t off = (size_t) (onset + (int) (hiLen * fs)) + 60;
        const double st = g[off];
        for (size_t i = off; i < g.size(); ++i) if (g[i] <= st * 0.2) return ((double) i - off) / fs;
        return -1.0;
    };
    const double rs = rt (shortB, 0.03), rl = rt (longB, 2.0);
    report ("Programme-dependent release (long sustain recovers slower)", rl > rs * 1.2, fmt ("to 20%%: 30 ms burst %.0f ms, 2 s sustain %.0f ms", rs * 1e3, rl * 1e3));

    // ABI overshoot
    auto abi = grTrace (4.0, 4.0, 6, -20.0, -50.0, 0.2, 0.2);
    double peak = 0.0; for (size_t i = (size_t) onset; i < (size_t) (onset + (int) (0.05 * fs)); ++i) peak = std::max (peak, abi[i]);
    const double settled = abi[(size_t) (onset + (int) (0.19 * fs))];
    report ("All-Buttons-In: GR overshoot on onset", peak > settled * 1.1 && peak < 40.0, fmt ("peak %.1f dB vs settled %.1f dB", peak, settled));
}

static void testAliasing()
{
  FILE* f = openCsv ("aliasing.csv", "scenario,oversampling,alias_db_rel_fund");
  for (int scen = 0; scen < 2; ++scen)
  {
    double prev = 0.0, first = 0.0;
    for (int st = 0; st <= 4; ++st)
    {
        Rig rig (48000.0, st);
        StripSettings s = cleanPre(); s.osStages = st;
        if (scen == 0) { s.pre.inputMode = 0; s.pre.gainStep = 4; s.pre.level = 1.0; s.comp.ratio = 6; s.comp.inputDb = -10.0; s.comp.attack = 7; s.comp.release = 7; }
        else { s.pre.gainStep = 4; s.pre.level = 1.6; s.comp.ratio = 2; s.comp.inputDb = -14.0; s.comp.attack = 4; s.comp.release = 4; }
        rig.st = s; rig.settle();
        Coherent co;
        const double f0 = co.snap (7351.0);
        auto y = renderSteady (rig, [&] (double t) { return 0.25 * std::sin (kTwoPi * f0 * t); }, co.N);
        auto m = spectrumMag (y);
        const int k = co.bin (f0);
        double harm = 0.0, alias = 0.0;
        for (int i = co.bin (30.0); i < (int) m.size(); ++i)
        {
            // harmonics land on multiples of k (and their images are not aliases)
            const bool isHarm = (i % k) <= 2 || (k - (i % k)) <= 2;
            // compressor modulation sidebands around harmonics: exclude +-40 Hz
            bool nearHarm = false;
            for (int h = 1; h * k < (int) m.size() + 40; ++h) if (std::abs (i - h * k) < co.bin (40.0)) nearHarm = true;
            if (isHarm || nearHarm) harm += m[(size_t) i] * m[(size_t) i];
            else alias += m[(size_t) i] * m[(size_t) i];
        }
        const double rel = 10.0 * std::log10 (alias / (m[(size_t) k] * m[(size_t) k]) + 1e-30);
        if (st == 0) first = rel;
        if (f) std::fprintf (f, "%s,%d,%.2f\n", scen == 0 ? "extreme" : "typical", 1 << st, rel);
        std::printf ("      aliasing %s x%-2d: %.1f dB (non-harmonic energy re fundamental, 7.35 kHz)\n", scen == 0 ? "extreme" : "typical", 1 << st, rel);
        prev = rel;
    }
    report (std::string ("Aliasing vs oversampling, ") + (scen == 0 ? "extreme drive" : "typical vocal setting"), prev < first - 20.0,
            fmt ("x1 %.1f dB -> x16 %.1f dB", first, prev));
  }
  if (f) std::fclose (f);
}

static void testStereo()
{
    auto run = [] (bool link) {
        Rig rig (48000.0, 2);
        StripSettings s; s.preOn = false; s.comp.ratio = 2; s.comp.inputDb = -10.0; s.link = link;
        rig.st = s; rig.settle();
        std::vector<double> l (48000), r (48000);
        for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.4 * std::sin (kTwoPi * 1000.0 * i / 48000.0); r[i] = 0.01 * std::sin (kTwoPi * 440.0 * i / 48000.0); }
        rig.run (l, r);
        double rr = 0; for (size_t i = 24000; i < r.size(); ++i) rr = std::max (rr, std::abs (r[i]));
        return rr;
    };
    const double unl = run (false), lnk = run (true);
    report ("Stereo link: loud L reduces quiet R", lnk < unl * 0.7, fmt ("R peak unlinked %.4f, linked %.4f", unl, lnk));
    // channel tolerance: identical input -> slightly different but correlated output
    Rig rig (48000.0, 2); rig.st = cleanPre(); rig.st.pre.inputMode = 0; rig.st.pre.gainStep = 3; rig.st.pre.level = 2.0; rig.settle();
    std::vector<double> l (48000), r (48000);
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.1 * std::sin (kTwoPi * 200.0 * i / 48000.0);
    rig.run (l, r);
    double d2 = 0, s2 = 0; for (size_t i = 24000; i < l.size(); ++i) { d2 += (l[i] - r[i]) * (l[i] - r[i]); s2 += l[i] * l[i]; }
    const double diff = 10.0 * std::log10 (d2 / s2 + 1e-30);
    report ("L/R component tolerance (dual-mono realism)", diff < -25.0 && diff > -90.0, fmt ("L-R difference %.1f dB re signal", diff));
}

static void testCpu()
{
    FILE* f = openCsv ("cpu.csv", "sample_rate,oversampling,realtime_factor,cpu_pct_one_core");
    for (double sr : { 48000.0, 96000.0 })
        for (int st = 0; st <= 4; ++st)
        {
            Rig rig (sr, st);
            StripSettings s = cleanPre(); s.comp.ratio = 2; s.comp.inputDb = -18.0; s.osStages = st;
            rig.st = s; rig.settle();
            const int n = (int) (sr * 5.0);
            std::vector<double> l ((size_t) n), r ((size_t) n);
            Noise nz (7);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.1 * nz.uniform();
            const auto t0 = std::chrono::high_resolution_clock::now();
            rig.run (l, r, 256);
            const double dt = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
            const double rt = 5.0 / dt;
            if (f) std::fprintf (f, "%.0f,%d,%.2f,%.2f\n", sr, 1 << st, rt, 100.0 / rt);
            std::printf ("      CPU %3.0f kHz x%-2d: %7.1fx real time  (%.2f %% of one core, stereo)\n", sr / 1000, 1 << st, rt, 100.0 / rt);
            if (sr == 48000.0 && st == 2) report ("CPU stereo @48 kHz x4 (default) runs faster than real time", rt > 2.0, fmt ("%.1fx real time (%.2f %% of one core)", rt, 100.0 / rt));
        }
    if (f) std::fclose (f);
}

static void testStability()
{
    Rig rig (44100.0, 1);
    Noise rnd (123);
    double maxAbs = 0.0;
    bool finite = true;
    std::vector<double> l (441), r (441);
    long t = 0;
    for (int blk = 0; blk < 3000; ++blk) // ~30 s, new random settings every 10 ms
    {
        auto& s = rig.st;
        auto u = [&] { return 0.5 * (rnd.uniform() + 1.0); };
        s.preOn = u() > 0.2; s.polarity = u() > 0.5;
        s.pre.inputMode = (int) (u() * 3) % 3; s.pre.impedance = u() > 0.5; s.pre.pad = u() > 0.5; s.pre.lowCut = (int) (u() * 4) % 4;
        s.pre.gainStep = (int) (u() * 5) % 5; s.pre.level = u() * 10; s.pre.loFreq = (int) (u() * 3) % 3; s.pre.hiFreq = (int) (u() * 3) % 3;
        s.pre.loGainStep = (int) (u() * 11) % 11; s.pre.hiGainStep = (int) (u() * 11) % 11; s.pre.load600 = u() > 0.5;
        s.comp.inputDb = -48 + 48 * u(); s.comp.outputDb = -48 + 48 * u(); s.comp.attack = u() * 7; s.comp.release = 1 + 6 * u();
        s.comp.ratio = (int) (u() * 7) % 7; s.routing = u() > 0.5; s.mix = u(); s.inTrimDb = -24 + 48 * u(); s.outTrimDb = -24 + 48 * u();
        s.autoGain = u() > 0.5; s.link = u() > 0.5; s.noise = u() > 0.5;
        if (blk % 500 == 0) s.osStages = (int) (u() * 5) % 5;
        rig.apply();
        for (size_t i = 0; i < l.size(); ++i, ++t)
        {
            const double sig = (blk / 100) % 3 == 0 ? rnd.uniform() * 2.0 : std::sin (kTwoPi * (30.0 + 40 * (blk % 50)) * t / 44100.0) * (blk % 7 == 0 ? 4.0 : 0.5);
            l[i] = sig; r[i] = (blk % 11 == 0) ? 0.0 : -sig * 0.7;
            if (blk % 97 == 0) l[i] = r[i] = 1.0e-38; // denormal bait
        }
        rig.run (l, r, (blk % 5) + 1 + (int) (u() * 400));
        for (size_t i = 0; i < l.size(); ++i)
        {
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) finite = false;
            maxAbs = std::max (maxAbs, std::max (std::abs (l[i]), std::abs (r[i])));
        }
    }
    report ("Stability: 30 s random automation, extreme input", finite && maxAbs < 1000.0, fmt ("all samples finite, max |out| %.1f", maxAbs));
}

static void testSampleRates()
{
    bool ok = true; std::string det;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        Rig rig (sr, sr > 100000.0 ? 1 : 2);
        StripSettings s = cleanPre(); s.comp.ratio = 2; s.comp.inputDb = -20.0; s.osStages = sr > 100000.0 ? 1 : 2;
        rig.st = s; rig.settle();
        const double g = measureGainDb (rig, 1000.0, -30.0);
        Rig rig2 (sr, sr > 100000.0 ? 1 : 2); rig2.st = s; rig2.st.comp.ratio = 1; rig2.settle();
        const double g2 = measureGainDb (rig2, 1000.0, -30.0);
        det += fmt ("%.1fk: %.2f dB  ", sr / 1000, g - g2);
        ok = ok && std::isfinite (g);
    }
    report ("All sample rates run (44.1 .. 192 kHz)", ok, det);
}

int main (int argc, char** argv)
{
    if (argc > 1) outDir = argv[1];
    std::printf ("V76 Vintage Channel Strip - DSP measurement suite\n\n");
    const auto t0 = std::chrono::high_resolution_clock::now();
    testOversampler();
    testNullAndLatency();
    testFrequencyResponse();
    testNominalGain();
    testEq();
    testDistortion();
    testImd();
    testStaticCurves();
    testTiming();
    testAliasing();
    testStereo();
    testSampleRates();
    testCpu();
    testStability();
    const double dt = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    std::printf ("\n%d failure(s), %.1f s\n", failures, dt);
    if (FILE* f = std::fopen ((outDir + "/summary.txt").c_str(), "w"))
    {
        for (auto& s : summary) std::fprintf (f, "%s\n", s.c_str());
        std::fprintf (f, "%d failure(s)\n", failures);
        std::fclose (f);
    }
    return failures == 0 ? 0 : 1;
}
