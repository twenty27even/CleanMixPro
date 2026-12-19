// Stage 1 - Core DSP tests: biquads, EQ, HPF/LPF, smoothing, denormals, gain compensation, bypass.
#include "TestUtil.h"
#include "DSP/ParametricEQ.h"
#include "DSP/AutoGain.h"
#include "DSP/BypassFader.h"

using namespace cmp;
using namespace tu;
constexpr double FS = 48000.0;

static void processBlocks (ParametricEQ& eq, std::vector<float>& L, std::vector<float>& R, int block)
{
    const int n = (int) L.size();
    for (int pos = 0; pos < n; pos += block)
        eq.process (L.data() + pos, R.data() + pos, std::min (block, n - pos));
}

static ParametricEQParams testChain()
{
    ParametricEQParams p;
    p.hpf = { true, 60.0f, 24 };
    p.lpf = { true, 16000.0f, 12 };
    p.bands[0] = { true, FilterType::LowShelf,  120.0f, 0.7f,  3.0f };
    p.bands[1] = { true, FilterType::Peak,      300.0f, 1.4f, -4.0f };
    p.bands[2] = { true, FilterType::Peak,     1000.0f, 2.0f,  6.0f };
    p.bands[3] = { true, FilterType::Peak,     3500.0f, 1.0f, -3.0f };
    p.bands[4] = { true, FilterType::HighShelf, 8000.0f, 0.7f, 2.5f };
    p.bands[5].enabled = p.bands[6].enabled = p.bands[7].enabled = false;
    return p;
}

// ---- T1: analytic filter designs ------------------------------------------------------------
static void testAnalyticDesigns()
{
    auto db = [] (FilterType t, double f0, double q, double g, double f) { return biquadMagnitudeDb (makeBiquad (t, FS, f0, q, g), FS, f); };
    double e1 = std::abs (db (FilterType::Peak, 1000, 1.0, 6.0, 1000) - 6.0);
    double e2 = std::abs (db (FilterType::Peak, 250, 2.0, -9.0, 250) + 9.0);
    double e3 = std::abs (db (FilterType::LowShelf, 200, 0.707, 4.0, 5) - 4.0);
    double e4 = std::abs (db (FilterType::HighShelf, 4000, 0.707, -5.0, 22000) + 5.0);
    check (std::max ({ e1, e2, e3, e4 }) < 0.05, "T1a Peak/shelf gains hit the requested dB",
           fmt ("peak+6 err %.4f, peak-9 err %.4f, lowshelf DC err %.4f, highshelf top err %.4f dB", e1, e2, e3, e4));
    double hp = db (FilterType::HighPass, 1000, 0.70710678, 0, 1000), lp = db (FilterType::LowPass, 1000, 0.70710678, 0, 1000);
    check (std::abs (hp + 3.0103) < 0.01 && std::abs (lp + 3.0103) < 0.01, "T1b HP/LP are -3.01 dB at cutoff (Butterworth)",
           fmt ("HP %.4f dB, LP %.4f dB", hp, lp));
    double nt = db (FilterType::Notch, 1000, 5.0, 0, 1000);
    check (nt < -60.0, "T1c Notch is deep at centre", fmt ("%.1f dB", nt));
}

// ---- T2: butterworth cascade vs exact Butterworth formula ------------------------------------
static void testCutSlopes()
{
    // Exact digital Butterworth law (bilinear transform, prewarped cutoff):
    //   |H_lp|^2 = 1 / (1 + (tan(w/2)/tan(wc/2))^(2N)),  |H_hp|^2 = 1 / (1 + (tan(wc/2)/tan(w/2))^(2N))
    double worst = 0, at_fc = 0;
    const double wc = kPi * 1000.0 / FS;
    for (int slope : { 12, 24, 36, 48 })
    {
        const int N = slope / 6;
        for (double f : { 60.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
        {
            const double r = std::tan (kPi * f / FS) / std::tan (wc);
            const double hpRef = -10.0 * std::log10 (1.0 + std::pow (1.0 / r, 2.0 * N));
            const double lpRef = -10.0 * std::log10 (1.0 + std::pow (r, 2.0 * N));
            const double hp = CutFilter::responseDb (CutFilter::Kind::HighPass, FS, f, 1000, slope);
            const double lp = CutFilter::responseDb (CutFilter::Kind::LowPass,  FS, f, 1000, slope);
            if (hpRef > -120) worst = std::max (worst, std::abs (hp - hpRef));
            if (lpRef > -120) worst = std::max (worst, std::abs (lp - lpRef));
        }
        at_fc = std::max (at_fc, std::abs (CutFilter::responseDb (CutFilter::Kind::HighPass, FS, 1000, 1000, slope) + 3.0103));
        at_fc = std::max (at_fc, std::abs (CutFilter::responseDb (CutFilter::Kind::LowPass,  FS, 1000, 1000, slope) + 3.0103));
    }
    check (worst < 0.01 && at_fc < 0.01, "T2 HPF/LPF 12/24/36/48 dB/oct match the exact digital Butterworth law",
           fmt ("worst deviation %.5f dB (all slopes, 9 frequencies, down to -120 dB), -3 dB point error %.5f dB", worst, at_fc));
}

// ---- T3: real audio through the full chain matches the analytic response ---------------------
static double measureDb (const ParametricEQParams& p, double f, double* lrDiff = nullptr)
{
    ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
    const int total = 96000, W = cycleWindow (f);
    auto L = sine (f, 0.1, total), R = L; auto in = L;
    processBlocks (eq, L, R, 512);
    if (lrDiff) { double m = 0; for (size_t i = 0; i < L.size(); ++i) m = std::max (m, (double) std::abs (L[i] - R[i])); *lrDiff = m; }
    return linToDb (rmsRange (L, total - W, W) / rmsRange (in, total - W, W));
}
static void testChainResponse()
{
    const auto p = testChain();
    double worst = 0, lr = 0, worstFreq = 0;
    for (double f : { 30.0, 60.0, 120.0, 250.0, 500.0, 1000.0, 2000.0, 3500.0, 8000.0, 12000.0, 16000.0, 20000.0 })
    {
        double d; const double err = std::abs (measureDb (p, f, &d) - ParametricEQ::responseDb (p, FS, f));
        lr = std::max (lr, d); if (err > worst) { worst = err; worstFreq = f; }
    }
    check (worst < 0.05, "T3a Measured audio response == analytic response (HPF+5 bands+LPF, 12 frequencies)",
           fmt ("worst error %.4f dB at %.0f Hz", worst, worstFreq));
    check (lr == 0.0, "T3b Left/right identical for identical input", fmt ("max L-R difference %.3g", lr));

    // channel independence: right channel silent stays exactly silent
    ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
    auto L = noise (0.5, 20000, 7); std::vector<float> R (20000, 0.0f);
    processBlocks (eq, L, R, 256);
    check (maxAbs (R) == 0.0, "T3c No crosstalk between channels", fmt ("right-channel peak %.3g", maxAbs (R)));
}

// ---- T4: transparency when flat -------------------------------------------------------------
static void testFlat()
{
    ParametricEQParams p; // 8 enabled bands at 0 dB, cut filters off
    ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
    auto in = noise (0.8, 48000, 3); auto L = in, R = in;
    processBlocks (eq, L, R, 480);
    double m = 0; for (size_t i = 0; i < in.size(); ++i) m = std::max (m, (double) std::abs (L[i] - in[i]));
    check (m < 1.0e-6, "T4 Flat EQ (all bands 0 dB) is transparent", fmt ("max sample error %.3g (float resolution ~6e-8)", m));
}

// ---- T5: smooth parameter changes (no clicks) ------------------------------------------------
static void testNoClicks()
{
    const double w = kTwoPi * 1000.0 / FS;
    {   // gain 0 -> +12 dB step while a 1 kHz tone plays
        ParametricEQParams p; p.bands[3] = { true, FilterType::Peak, 1000.0f, 2.0f, 0.0f };
        ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
        auto L = sine (1000, 0.5, 48000), R = L;
        for (int pos = 0; pos < 48000; pos += 128)
        {
            if (pos == 24000) { p.bands[3].gainDb = 12.0f; eq.setParams (p); }
            eq.process (L.data() + pos, R.data() + pos, 128);
        }
        const double bound = 0.5 * dbToLin (12.0) * w * 1.05, step = maxStep (L);
        check (step <= bound, "T5a +12 dB gain jump produces no click",
               fmt ("max sample step %.4f <= sine slope bound %.4f; final level %.2f dB", step, bound, linToDb (rmsRange (L, 40000, 4800) / rmsRange (sine (1000, 0.5, 48000), 40000, 4800))));
        // sanity: the metric must be able to see a real click
        auto x = sine (1000, 0.5, 48000); for (size_t i = 24012; i < x.size(); ++i) x[i] *= 4.0f;
        check (maxStep (x) > bound, "T5b Click metric is sensitive (abrupt x4 gain switch is detected)", fmt ("abrupt switch step %.4f > bound %.4f", maxStep (x), bound));
    }
    {   // abrupt frequency + Q + gain jump of a narrow boost on noise
        ParametricEQParams p; p.bands[3] = { true, FilterType::Peak, 200.0f, 4.0f, 12.0f };
        ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
        auto L = noise (0.25, 96000, 11), R = L;
        for (int pos = 0; pos < 96000; pos += 100)
        {
            if (pos % 9600 == 0) { p.bands[3].freq = (pos / 9600) % 2 ? 5000.0f : 200.0f; p.bands[3].gainDb = (pos / 9600) % 3 ? 12.0f : -12.0f; eq.setParams (p); }
            eq.process (L.data() + pos, R.data() + pos, std::min (100, 96000 - pos));
        }
        check (allFinite (L) && maxAbs (L) < 2.0, "T5c Violent freq/gain jumps stay bounded on noise", fmt ("peak %.3f (input peak 0.25)", maxAbs (L)));
    }
}

// ---- T6: denormals ----------------------------------------------------------------------------
static void testDenormals()
{
    auto countSub = [] (double v) { return std::fpclassify (v) == FP_SUBNORMAL ? 1 : 0; };
    const auto c = makeBiquad (FilterType::LowPass, FS, 100.0, 0.7071, 0.0);
    int withFlush = 0, withoutFlush = 0;
    for (int pass = 0; pass < 2; ++pass)
    {
        Biquad b; b.setCoeffs (c); b.flushEnabled = (pass == 0);
        int cnt = 0; double y = b.process (1.0); cnt += countSub (y);
        for (int i = 0; i < 300000; ++i) cnt += countSub (b.process (0.0));
        (pass == 0 ? withFlush : withoutFlush) = cnt;
    }
    check (withoutFlush > 0, "T6a Control: without flushing, a decaying IIR tail DOES enter the denormal range", fmt ("%d denormal samples (proves the test can detect them)", withoutFlush));
    check (withFlush == 0, "T6b With flushing, zero denormal samples", fmt ("%d denormal samples", withFlush));

    ParametricEQParams p; p.lpf = { true, 100.0f, 48 }; p.hpf = { true, 20.0f, 24 };
    ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
    std::vector<float> L (400000, 0.0f), R; L[0] = 1.0f; R = L;
    processBlocks (eq, L, R, 512);
    int sub = 0; for (float v : L) sub += (std::fpclassify (v) == FP_SUBNORMAL);
    check (sub == 0 && allFinite (L), "T6c Full chain: impulse tail through 100 Hz LPF/20 Hz HPF has no denormal output samples", fmt ("%d denormal samples over 400000", sub));
}

// ---- T7: gain compensation ---------------------------------------------------------------------
static void testAutoGain()
{
    ParametricEQParams p;
    p.bands[0] = { true, FilterType::LowShelf,  2000.0f, 0.7f, 9.0f };
    p.bands[4] = { true, FilterType::Peak,      5000.0f, 0.5f, 6.0f };
    const int total = 288000, W = 48000;   // 6 s, measure last 1 s
    auto in = noise (0.3, total, 21);

    auto run = [&] (bool comp, double* endGainDb) {
        ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
        AutoGain ag; ag.prepare (FS); ag.setEnabled (comp);
        auto L = in, R = in; auto dl = in, dr = in;
        for (int pos = 0; pos < total; pos += 512)
        {
            const int n = std::min (512, total - pos);
            eq.process (L.data() + pos, R.data() + pos, n);
            ag.process (dl.data() + pos, dr.data() + pos, L.data() + pos, R.data() + pos, n);
        }
        if (endGainDb) *endGainDb = ag.currentGainDb();
        return linToDb (rmsRange (L, total - W, W) / rmsRange (in, total - W, W));
    };
    double g; const double off = run (false, nullptr), on = run (true, &g);
    check (off > 1.5, "T7a Control: this EQ setting raises loudness without compensation", fmt ("+%.2f dB", off));
    check (std::abs (on) < 0.5, "T7b Gain compensation restores loudness within +/-0.5 dB", fmt ("residual %.3f dB (applied %.2f dB)", on, g));

    {   // steady sine: no gain pumping
        ParametricEQParams q; q.bands[3] = { true, FilterType::Peak, 1000.0f, 1.0f, 6.0f };
        ParametricEQ eq; eq.prepare (FS); eq.setParams (q, true); AutoGain ag; ag.prepare (FS);
        const int n = 240000; auto x = sine (1000, 0.3, n), L = x, R = x, dl = x, dr = x;
        for (int pos = 0; pos < n; pos += 512)
        { const int m = std::min (512, n - pos); eq.process (L.data() + pos, R.data() + pos, m); ag.process (dl.data() + pos, dr.data() + pos, L.data() + pos, R.data() + pos, m); }
        double lo = 1e9, hi = -1e9;
        for (int s = 144000; s + 4800 <= n; s += 4800) { const double d = linToDb (rmsRange (L, s, 4800) / rmsRange (x, s, 4800)); lo = std::min (lo, d); hi = std::max (hi, d); }
        check (hi - lo < 0.1 && std::abs (0.5 * (hi + lo)) < 0.3, "T7c Steady tone: compensation is stable (no pumping)", fmt ("level ripple %.4f dB, mean error %.3f dB", hi - lo, 0.5 * (hi + lo)));
    }
    {   // clamp + silence
        ParametricEQParams q; q.bands[7] = { true, FilterType::LowShelf, 20000.0f, 0.7f, 20.0f };
        ParametricEQ eq; eq.prepare (FS); eq.setParams (q, true); AutoGain ag; ag.prepare (FS);
        const int n = 144000; auto x = noise (0.1, n, 5), L = x, R = x, dl = x, dr = x;
        for (int pos = 0; pos < n; pos += 512)
        { const int m = std::min (512, n - pos); eq.process (L.data() + pos, R.data() + pos, m); ag.process (dl.data() + pos, dr.data() + pos, L.data() + pos, R.data() + pos, m); }
        const double gdb = ag.currentGainDb();
        std::vector<float> z (48000, 0.0f), zr = z, zl2 = z, zr2 = z;
        ag.process (zl2.data(), zr2.data(), z.data(), zr.data(), 48000);
        check (gdb >= -6.01 && gdb < -5.5 && maxAbs (z) == 0.0 && std::abs (ag.currentGainDb() - gdb) < 0.01,
               "T7d Correction clamps at -6 dB; silence is passed cleanly and gain is held", fmt ("gain %.3f dB before silence, %.3f after", gdb, ag.currentGainDb()));
    }
}

// ---- T8: bypass crossfade ------------------------------------------------------------------------
static void testBypass()
{
    const int n = 48000, tog = 24012; // toggle at a sine peak so an abrupt switch would be a real discontinuity
    auto dry = sine (1000, 0.3, n); std::vector<float> wet (dry.size());
    for (size_t i = 0; i < dry.size(); ++i) wet[i] = 3.0f * dry[i];
    BypassFader f; f.prepare (FS, 15.0); f.snap (false);
    auto outL = wet, outR = wet;
    for (int pos = 0; pos < n; pos += 100)
    {
        if (pos <= tog && tog < pos + 100) { /* split block at toggle point */
            const int a = tog - pos; f.process (dry.data() + pos, dry.data() + pos, outL.data() + pos, outR.data() + pos, a);
            f.setBypassed (true);
            f.process (dry.data() + tog, dry.data() + tog, outL.data() + tog, outR.data() + tog, 100 - a);
        } else f.process (dry.data() + pos, dry.data() + pos, outL.data() + pos, outR.data() + pos, std::min (100, n - pos));
    }
    const double bound = 0.9 * kTwoPi * 1000 / FS * 1.05;
    int settled = -1; for (int i = n - 1; i >= tog; --i) if (std::abs (outL[(size_t) i] - dry[(size_t) i]) > 1e-6) { settled = i - tog + 1; break; }
    double tailErr = 0; for (int i = tog + 800; i < n; ++i) tailErr = std::max (tailErr, (double) std::abs (outL[(size_t) i] - dry[(size_t) i]));
    check (maxStep (outL) <= bound, "T8a Bypass toggle is click-free", fmt ("max step %.4f <= %.4f", maxStep (outL), bound));
    check (settled > 0 && settled > 600 && settled < 800 && tailErr == 0.0, "T8b Fade lasts ~15 ms and ends bit-exact dry", fmt ("settled after %d samples (%.1f ms), tail error %.3g", settled, settled / 48.0, tailErr));
    auto hard = wet; for (size_t i = (size_t) tog; i < hard.size(); ++i) hard[i] = dry[i];
    check (maxStep (hard) > bound, "T8c Click metric is sensitive (hard switch detected)", fmt ("hard switch step %.4f > %.4f", maxStep (hard), bound));
}

// ---- T9: fuzz / stability ---------------------------------------------------------------------------
static void testFuzz()
{
    Rng r; r.s = 99; ParametricEQ eq; eq.prepare (FS);
    auto in = noise (0.5, 4096, 3); bool finite = true; double peak = 0; long samples = 0;
    const FilterType types[] = { FilterType::Peak, FilterType::LowShelf, FilterType::HighShelf, FilterType::Notch, FilterType::BandPass };
    for (int it = 0; it < 1500; ++it)
    {
        ParametricEQParams p;
        for (auto& b : p.bands)
        {
            b.enabled = r.uni01() > 0.2; b.type = types[(int) (r.uni01() * 4.999)];
            b.freq = (float) std::exp (std::log (5.0) + r.uni01() * (std::log (30000.0) - std::log (5.0)));
            b.q = (float) std::exp (std::log (0.05) + r.uni01() * (std::log (30.0) - std::log (0.05)));
            b.gainDb = (float) (-30.0 + 60.0 * r.uni01());
        }
        p.hpf = { r.uni01() > 0.5, (float) (5 + r.uni01() * 20000), 12 * (1 + (int) (r.uni01() * 3.99)) };
        p.lpf = { r.uni01() > 0.5, (float) (5 + r.uni01() * 30000), 12 * (1 + (int) (r.uni01() * 3.99)) };
        eq.setParams (p);
        const int n = 64 + (int) (r.uni01() * 960);
        std::vector<float> L (in.begin(), in.begin() + n), R = L;
        eq.process (L.data(), R.data(), n);
        finite = finite && allFinite (L) && allFinite (R); peak = std::max (peak, maxAbs (L)); samples += n;
    }
    check (finite, "T9 Fuzz: 1500 random parameter sets (freq 5-30k Hz, Q 0.05-30, +/-30 dB, all types) never produce NaN/Inf",
           fmt ("%ld samples processed, peak magnitude %.1f", samples, peak));
}

// ---- T10: block-size independence -----------------------------------------------------------------------
static void testBlockSizes()
{
    const auto p = testChain(); const auto in = noise (0.4, 20000, 8);
    std::vector<float> ref; double worst = 0;
    for (int blk : { 512, 1, 7, 64, 333, 4096 })
    {
        ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true); auto L = in, R = in; processBlocks (eq, L, R, blk);
        if (ref.empty()) ref = L; else for (size_t i = 0; i < L.size(); ++i) worst = std::max (worst, (double) std::abs (L[i] - ref[i]));
    }
    check (worst == 0.0, "T10 Output is bit-identical for host block sizes 1, 7, 64, 333, 512, 4096", fmt ("max difference %.3g", worst));
}

// ---- T11: CPU ---------------------------------------------------------------------------------------------
static void testCpu()
{
    auto p = testChain(); p.hpf.slopeDb = 48; p.lpf.slopeDb = 48; for (auto& b : p.bands) b.enabled = true;
    ParametricEQ eq; eq.prepare (FS); eq.setParams (p, true);
    auto L = noise (0.3, 480000, 2), R = L;
    const double t0 = nowSec(); processBlocks (eq, L, R, 512); const double dt = nowSec() - t0;
    check (dt / 10.0 < 0.05, "T11 CPU: worst-case EQ (8 bands + 48 dB/oct HPF & LPF, stereo, 48 kHz)",
           fmt ("%.2f%% of one core (%.0fx realtime) on the build sandbox, -O2", 100.0 * dt / 10.0, 10.0 / dt));
}

int main()
{
    std::printf ("CLEANMIX PRO - Stage 1: Core DSP tests\n\n");
    testAnalyticDesigns(); testCutSlopes(); testChainResponse(); testFlat(); testNoClicks();
    testDenormals(); testAutoGain(); testBypass(); testFuzz(); testBlockSizes(); testCpu();
    return finish ("Stage 1");
}
