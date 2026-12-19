// Stage 2 - Dynamics & stereo tests: compressor timing/curve, multiband, crossover, dynamic EQ, M/S width, mono compatibility.
#include "TestUtil.h"
#include "DSP/MultibandCompressor.h"
#include "DSP/StereoProcessor.h"

using namespace cmp; using namespace tu;
constexpr double FS = 48000.0;

template <class F>
static double toneGainDb (double f, double levelDb, F&& proc, int total = 96000)
{
    const double amp = dbToLin (levelDb);
    auto x = sine (f, amp, total), L = x, R = x;
    for (int pos = 0; pos < total; pos += 512) proc (L.data() + pos, R.data() + pos, std::min (512, total - pos));
    const int W = cycleWindow (f);
    return linToDb (rmsRange (L, total - W, W) / rmsRange (x, total - W, W));
}

static MultibandParams neutralMb()
{
    MultibandParams p; p.xover1 = 500.0f; p.xover2 = 4000.0f;
    for (auto& b : p.bands) { b.enabled = false; }
    return p;
}

// ---- Crossover ----------------------------------------------------------------------------------
static void testCrossover()
{
    MultibandParams flat = neutralMb(); for (auto& b : flat.bands) b = { true, 0.0f, 1.0f, 10.0f, 100.0f, 0.0f, 0.0f };   // active but 1:1
    MultibandCompressor mb; mb.prepare (FS); mb.setParams (flat, true);
    double worst = 0, wf = 0;
    for (double f : { 25.0, 60.0, 150.0, 300.0, 500.0, 700.0, 1500.0, 3000.0, 4000.0, 5000.0, 8000.0, 14000.0, 20000.0 })
    {
        mb.reset();
        const double g = toneGainDb (f, -12, [&] (float* l, float* r, int n) { mb.process (l, r, n); });
        if (std::abs (g) > worst) { worst = std::abs (g); wf = f; }
    }
    {   // all bands off: crossover skipped, signal is bit-exact (no phase shift)
        MultibandCompressor off; off.prepare (FS); off.setParams (neutralMb(), true);
        auto in = noise (0.5, 20000, 6); auto L = in, R = in; off.process (L.data(), R.data(), 20000);
        double m = 0; for (size_t i = 0; i < in.size(); ++i) m = std::max (m, (double) std::abs (L[i] - in[i]));
        check (m == 0.0, "T1c With every band off the module is bit-exact (crossover skipped, no phase shift)", fmt ("max difference %.3g", m));
    }
    check (worst < 0.05, "T1a 3-band LR4 crossover sums to a flat magnitude (13 frequencies, 25 Hz - 20 kHz)", fmt ("worst deviation %.4f dB at %.0f Hz", worst, wf));

    // each band is actually band-limited: tone at 100 Hz must show up mostly in the low band
    Crossover3 xo; xo.prepare (FS); xo.setFreqs (500, 4000, true);
    auto x = sine (100, 1.0, 48000); double e[3] = { 0, 0, 0 };
    for (int i = 0; i < 48000; ++i) { auto b = xo.split (x[(size_t) i], x[(size_t) i]); if (i >= 24000) for (int k = 0; k < 3; ++k) e[k] += b.l[k] * b.l[k]; }
    const double mid = 10 * std::log10 (e[1] / e[0]), high = 10 * std::log10 (e[2] / e[0]);
    check (mid < -40 && high < -80, "T1b Band isolation: 100 Hz tone leaks <-40 dB into mid and <-80 dB into high", fmt ("mid %.1f dB, high %.1f dB relative to low", mid, high));
}

// ---- Multiband compressor ------------------------------------------------------------------------
static void testMultiband()
{
    {   // static curve in mid band: thr -20, ratio 4, hard knee. Level -8 -> GR = 12*(1-1/4) = 9 dB
        MultibandParams p = neutralMb(); p.bands[1] = { true, -20.0f, 4.0f, 5.0f, 100.0f, 0.0f, 0.0f };
        MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
        const double g = toneGainDb (1414.0, -8, [&] (float* l, float* r, int n) { mb.process (l, r, n); });
        check (std::abs (g + 9.0) < 0.7, "T2a Static compression curve (thr -20 dB, 4:1, level -8 dB -> -9 dB gain)", fmt ("measured %.2f dB (crossover leakage tolerance 0.7 dB)", g));
        check (std::abs (mb.grDb (0)) < 0.05 && std::abs (mb.grDb (2)) < 0.05, "T2b Other bands stay idle", fmt ("low GR %.3f dB, high GR %.3f dB", mb.grDb (0), mb.grDb (2)));
    }
    {   // below threshold -> transparent, and soft knee/makeup behave
        MultibandParams p = neutralMb(); for (auto& b : p.bands) b = { true, -20.0f, 4.0f, 5.0f, 100.0f, 0.0f, 0.0f };
        MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
        const double g = toneGainDb (1414.0, -45, [&] (float* l, float* r, int n) { mb.process (l, r, n); });
        check (std::abs (g) < 0.05, "T2c Signal below threshold is untouched", fmt ("%.4f dB", g));
        p.bands[1].makeupDb = 3.0f; mb.setParams (p, true); mb.reset();
        const double g2 = toneGainDb (1414.0, -45, [&] (float* l, float* r, int n) { mb.process (l, r, n); });
        check (std::abs (g2 - 3.0) < 0.5, "T2d Makeup gain applies to its band", fmt ("%.3f dB (expected ~+3, mid band only)", g2));
    }
    {   // band isolation of gain reduction: loud 100 Hz tone compresses low band only
        MultibandParams p = neutralMb(); for (auto& b : p.bands) b = { true, -20.0f, 4.0f, 5.0f, 100.0f, 0.0f, 0.0f };
        MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
        toneGainDb (100.0, -6, [&] (float* l, float* r, int n) { mb.process (l, r, n); });
        check (mb.grDb (0) > 5.0 && mb.grDb (1) < 0.2 && mb.grDb (2) < 0.05, "T2e 100 Hz tone only triggers the low band", fmt ("GR low %.2f / mid %.3f / high %.3f dB", mb.grDb (0), mb.grDb (1), mb.grDb (2)));
    }
    {   // stereo link: image must not shift
        MultibandParams p = neutralMb(); p.bands[1] = { true, -30.0f, 6.0f, 5.0f, 100.0f, 0.0f, 0.0f };
        MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
        auto a = sine (1414, 0.5, 96000), b = sine (1414, 0.05, 96000), L = a, R = b;
        for (int pos = 0; pos < 96000; pos += 512) mb.process (L.data() + pos, R.data() + pos, 512 > 96000 - pos ? 96000 - pos : 512);
        const int W = cycleWindow (1414);
        const double before = linToDb (rmsRange (a, 96000 - W, W) / rmsRange (b, 96000 - W, W));
        const double after  = linToDb (rmsRange (L, 96000 - W, W) / rmsRange (R, 96000 - W, W));
        check (std::abs (before - after) < 0.1 && mb.grDb (1) > 6.0, "T2f Stereo-linked detection preserves L/R balance", fmt ("L/R ratio %.3f dB before, %.3f dB after (GR %.1f dB)", before, after, mb.grDb (1)));
    }
    {   // timing: attack and release time constants (63.2% / 36.8% points)
        auto run = [&] (float attMs, float relMs, double& tAtt, double& tRel) {
            MultibandParams p = neutralMb(); p.bands[1] = { true, -30.0f, 10.0f, attMs, relMs, 0.0f, 0.0f };
            MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
            const int blk = 48, nBlocks = 1000;   // 1 ms resolution
            std::vector<double> gr;
            const auto quiet = sine (1414, dbToLin (-60), blk * nBlocks), loud = sine (1414, dbToLin (-10), blk * nBlocks);
            auto feed = [&] (const std::vector<float>& s, int offset) {
                for (int b = 0; b < nBlocks; ++b) { std::vector<float> l (s.begin() + b * blk, s.begin() + (b + 1) * blk), r = l; (void) offset; mb.process (l.data(), r.data(), blk); gr.push_back (mb.grDb (1)); }
            };
            feed (quiet, 0); const size_t stepUp = gr.size(); feed (loud, 0); const size_t stepDown = gr.size(); feed (quiet, 0);
            const double fin = gr[stepDown - 1];
            for (size_t i = stepUp; i < stepDown; ++i) if (gr[i] >= 0.632 * fin) { tAtt = (double) (i - stepUp); break; }
            for (size_t i = stepDown; i < gr.size(); ++i) if (gr[i] <= 0.368 * fin) { tRel = (double) (i - stepDown); break; }
        };
        double ta = 0, tr = 0; run (20.0f, 200.0f, ta, tr);
        check (ta > 15 && ta < 25 && tr > 150 && tr < 250, "T2g Attack/release time constants (set 20 ms / 200 ms)", fmt ("measured attack %.0f ms, release %.0f ms", ta, tr));
        run (5.0f, 80.0f, ta, tr);
        check (ta > 3.5 && ta < 7 && tr > 60 && tr < 105, "T2h Attack/release time constants (set 5 ms / 80 ms)", fmt ("measured attack %.0f ms, release %.0f ms", ta, tr));
    }
    {   // block independence
        MultibandParams p = neutralMb(); for (auto& b : p.bands) b = { true, -25.0f, 3.0f, 10.0f, 120.0f, 6.0f, 1.0f };
        auto in = noise (0.4, 30000, 17); std::vector<float> ref; double worst = 0;
        for (int blk : { 512, 1, 13, 128, 4096 })
        {
            MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true); auto L = in, R = in;
            for (int pos = 0; pos < 30000; pos += blk) mb.process (L.data() + pos, R.data() + pos, std::min (blk, 30000 - pos));
            if (ref.empty()) ref = L; else for (size_t i = 0; i < L.size(); ++i) worst = std::max (worst, (double) std::abs (L[i] - ref[i]));
        }
        check (worst == 0.0, "T2i Multiband output is bit-identical for block sizes 1, 13, 128, 512, 4096", fmt ("max difference %.3g", worst));
    }
    {   // enable/disable of a compressing band is click-free
        MultibandParams p = neutralMb(); p.bands[1] = { true, -40.0f, 8.0f, 1.0f, 50.0f, 0.0f, 0.0f };
        MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
        auto x = sine (1414, 0.5, 96000), L = x, R = x;
        for (int pos = 0; pos < 96000; pos += 128)
        { if (pos == 48000) { p.bands[1].enabled = false; mb.setParams (p); } mb.process (L.data() + pos, R.data() + pos, 128); }
        const double bound = 0.5 * kTwoPi * 1414.0 / FS * 1.2;
        check (maxStep (L, 2000) <= bound, "T2j Switching a heavily-compressing band off is click-free", fmt ("max step %.4f <= %.4f", maxStep (L, 2000), bound));
    }
}

// ---- Dynamic EQ ---------------------------------------------------------------------------------------
static void testDynamicEq()
{
    auto mk = [] (DynMode m, float thr, float ratio, float range) { DynEqParams p; p.mode = m; p.freq = 1000; p.q = 1.5f; p.thresholdDb = thr; p.ratio = ratio; p.rangeDb = range; p.kneeDb = 0; p.attackMs = 5; p.releaseMs = 100; return p; };
    {
        DynamicEqBand d; d.prepare (FS); d.setParams (mk (DynMode::Cut, -30, 4, 20), true);
        const double q = toneGainDb (1000, -50, [&] (float* l, float* r, int n) { d.process (l, r, n); });
        d.reset(); const double lo = toneGainDb (1000, -10, [&] (float* l, float* r, int n) { d.process (l, r, n); });
        check (std::abs (q) < 0.05, "T3a Dynamic EQ is transparent below threshold", fmt ("%.4f dB", q));
        check (std::abs (lo + 15.0) < 0.4, "T3b Cut: -10 dB tone, thr -30 dB, 4:1 -> -15 dB gain at band centre", fmt ("measured %.2f dB", lo));
        DynamicEqBand d2; d2.prepare (FS); d2.setParams (mk (DynMode::Cut, -30, 4, 6), true);
        const double rg = toneGainDb (1000, -10, [&] (float* l, float* r, int n) { d2.process (l, r, n); });
        check (std::abs (rg + 6.0) < 0.3, "T3c Range limit caps the cut at 6 dB", fmt ("measured %.2f dB", rg));
        DynamicEqBand d3; d3.prepare (FS); d3.setParams (mk (DynMode::Cut, -30, 4, 20), true);
        const double far = toneGainDb (100, -10, [&] (float* l, float* r, int n) { d3.process (l, r, n); });
        check (std::abs (far) < 0.5, "T3d Selective: a loud tone 3 octaves away does not trigger the band", fmt ("100 Hz tone at -10 dB changed by %.3f dB", far));
        DynamicEqBand d4; d4.prepare (FS); d4.setParams (mk (DynMode::Boost, -30, 4, 6), true);
        const double bg = toneGainDb (1000, -10, [&] (float* l, float* r, int n) { d4.process (l, r, n); });
        check (std::abs (bg - 6.0) < 0.3, "T3e Boost mode lifts the band above threshold (capped at +6 dB)", fmt ("measured +%.2f dB", bg));
    }
    {   // timing of the dynamic gain
        DynEqParams p = mk (DynMode::Cut, -30, 10, 30); p.attackMs = 20; p.releaseMs = 200;
        DynamicEqBand d; d.prepare (FS); d.setParams (p, true);
        const int blk = 48, nB = 1000; std::vector<double> g;
        const auto quiet = sine (1000, dbToLin (-60), blk * nB), loud = sine (1000, dbToLin (-10), blk * nB);
        auto feed = [&] (const std::vector<float>& s) { for (int b = 0; b < nB; ++b) { std::vector<float> l (s.begin() + b * blk, s.begin() + (b + 1) * blk), r = l; d.process (l.data(), r.data(), blk); g.push_back (-d.dynamicGainDb()); } };
        feed (quiet); const size_t up = g.size(); feed (loud); const size_t down = g.size(); feed (quiet);
        double ta = 0, tr = 0; const double fin = g[down - 1];
        for (size_t i = up; i < down; ++i) if (g[i] >= 0.632 * fin) { ta = (double) (i - up); break; }
        for (size_t i = down; i < g.size(); ++i) if (g[i] <= 0.368 * fin) { tr = (double) (i - down); break; }
        check (ta > 15 && ta < 26 && tr > 150 && tr < 260, "T3f Dynamic EQ attack/release (set 20 ms / 200 ms)", fmt ("measured %.0f ms / %.0f ms (final cut %.1f dB)", ta, tr, fin));
    }
    {   // no clicks while the band engages quickly
        DynEqParams p = mk (DynMode::Cut, -40, 6, 12); p.attackMs = 1; p.releaseMs = 30;
        DynamicEqBand d; d.prepare (FS); d.setParams (p, true);
        auto x = sine (1000, 0.4, 48000), L = x, R = x;
        for (size_t i = 0; i < 12000; ++i) { L[i] *= 0.001f; R[i] = L[i]; }  // quiet then suddenly loud at 12000
        for (int pos = 0; pos < 48000; pos += 100) d.process (L.data() + pos, R.data() + pos, std::min (100, 48000 - pos));
        const double bound = 0.4 * kTwoPi * 1000.0 / FS * 1.3;
        check (maxStep (L, 2) <= bound && allFinite (L), "T3g Fast-attack engagement is click-free", fmt ("max step %.4f <= %.4f", maxStep (L, 2), bound));
    }
    {   // block-size independence + fuzz
        DynEqParams p = mk (DynMode::Cut, -35, 3, 10); auto in = noise (0.3, 20000, 4); std::vector<float> ref; double worst = 0;
        for (int blk : { 512, 1, 17, 4096 })
        { DynamicEqBand d; d.prepare (FS); d.setParams (p, true); auto L = in, R = in; for (int pos = 0; pos < 20000; pos += blk) d.process (L.data() + pos, R.data() + pos, std::min (blk, 20000 - pos));
          if (ref.empty()) ref = L; else for (size_t i = 0; i < L.size(); ++i) worst = std::max (worst, (double) std::abs (L[i] - ref[i])); }
        check (worst == 0.0, "T3h Dynamic EQ is bit-identical across block sizes", fmt ("max difference %.3g", worst));
        Rng r; r.s = 5; bool ok = true; DynamicEqBand d; d.prepare (FS); auto x = noise (0.6, 2048, 9);
        for (int it = 0; it < 800; ++it)
        {
            DynEqParams q; q.enabled = r.uni01() > 0.2; q.mode = r.uni01() > 0.5 ? DynMode::Cut : DynMode::Boost;
            q.freq = (float) std::exp (std::log (20.0) + r.uni01() * std::log (1000.0)); q.q = (float) (0.1 + r.uni01() * 19.9);
            q.staticGainDb = (float) (-24 + 48 * r.uni01()); q.thresholdDb = (float) (-80 + 80 * r.uni01()); q.ratio = (float) (1 + 99 * r.uni01());
            q.attackMs = (float) (0.01 + 200 * r.uni01()); q.releaseMs = (float) (1 + 1000 * r.uni01()); q.rangeDb = (float) (30 * r.uni01()); q.kneeDb = (float) (24 * r.uni01());
            d.setParams (q); auto L = x, R = x; d.process (L.data(), R.data(), 2048); ok = ok && allFinite (L) && allFinite (R);
        }
        check (ok, "T3i Dynamic EQ fuzz: 800 random parameter sets, never NaN/Inf", "all outputs finite");
    }
}

// ---- Stereo / mid-side -----------------------------------------------------------------------------------------
static void testStereo()
{
    auto L0 = noise (0.5, 48000, 31), R0 = noise (0.5, 48000, 77);
    auto run = [&] (StereoParams p) { StereoProcessor sp; sp.prepare (FS); sp.setParams (p, true); auto L = L0, R = R0; for (int pos = 0; pos < 48000; pos += 480) sp.process (L.data() + pos, R.data() + pos, 480); return std::make_pair (L, R); };
    { auto [L, R] = run (StereoParams{}); double m = 0; for (size_t i = 0; i < L.size(); ++i) m = std::max ({ m, (double) std::abs (L[i] - L0[i]), (double) std::abs (R[i] - R0[i]) });
      check (m < 1e-6, "T4a Width 100% / 0 dB is transparent", fmt ("max error %.3g", m)); }
    double worstMono = 0;
    for (float w : { 0.0f, 0.5f, 1.5f, 2.0f })
    { StereoParams p; p.width = w; auto [L, R] = run (p); for (size_t i = 0; i < L.size(); ++i) worstMono = std::max (worstMono, (double) std::abs ((L[i] + R[i]) - (L0[i] + R0[i]))); }
    { StereoParams p; p.width = 1.7f; p.bassMono = true; auto [L, R] = run (p); for (size_t i = 0; i < L.size(); ++i) worstMono = std::max (worstMono, (double) std::abs ((L[i] + R[i]) - (L0[i] + R0[i]))); }
    check (worstMono < 1e-6, "T4b Mono compatibility: L+R is unchanged for width 0/50/150/200% and with bass-mono on", fmt ("max mono-sum difference %.3g", worstMono));
    { StereoParams p; p.width = 0.0f; auto [L, R] = run (p); double m = 0; for (size_t i = 0; i < L.size(); ++i) m = std::max (m, (double) std::abs (L[i] - R[i]));
      check (m < 1e-6, "T4c Width 0% collapses to true mono (L == R)", fmt ("max |L-R| %.3g", m)); }
    {   // correlation moves the right way
        auto corr = [&] (float w) { StereoParams p; p.width = w; auto [L, R] = run (p); return stereoCorrelation (L.data(), R.data(), 48000); };
        const double c0 = corr (0.0f), c1 = corr (1.0f), c2 = corr (1.5f);
        check (c0 > 0.999 && c1 < c0 && c2 < c1, "T4d Stereo correlation falls monotonically with width", fmt ("width 0%%: %.3f, 100%%: %.3f, 150%%: %.3f", c0, c1, c2)); }
    {   // bass mono: out-of-phase 60 Hz mostly removed, out-of-phase 2 kHz untouched
        auto side = [&] (double f, bool bass) { StereoProcessor sp; sp.prepare (FS); StereoParams p; p.bassMono = bass; p.bassMonoFreq = 120; sp.setParams (p, true);
            auto a = sine (f, 0.3, 96000), L = a, R = a; for (auto& v : R) v = -v;
            for (int pos = 0; pos < 96000; pos += 512) sp.process (L.data() + pos, R.data() + pos, std::min (512, 96000 - pos));
            const int W = cycleWindow (f); return linToDb (rmsRange (L, 96000 - W, W) / rmsRange (a, 96000 - W, W)); };
        const double lowOff = side (60, false), lowOn = side (60, true), hiOn = side (2000, true);
        check (std::abs (lowOff) < 0.01 && lowOn < -23.0 && std::abs (hiOn) < 0.05, "T4e Bass-mono: 60 Hz side content cut >23 dB (LR4 @120 Hz), 2 kHz side untouched", fmt ("60 Hz: %.2f dB off -> %.2f dB on; 2 kHz on: %.3f dB", lowOff, lowOn, hiOn)); }
    {   // width ramp is click-free
        StereoProcessor sp; sp.prepare (FS); StereoParams p; sp.setParams (p, true);
        auto a = sine (1000, 0.4, 48000), b = sine (1300, 0.4, 48000), L = a, R = b;
        for (int pos = 0; pos < 48000; pos += 128) { if (pos == 24000) { p.width = 2.0f; sp.setParams (p); } sp.process (L.data() + pos, R.data() + pos, 128); }
        const double bound = (0.4 + 0.4) * 2.0 * kTwoPi * 1300.0 / FS;   // generous worst case for the output spectrum
        check (maxStep (L) < bound && allFinite (L), "T4f Width 100% -> 200% change is smoothed", fmt ("max step %.4f", maxStep (L))); }
}

static void testCpu()
{
    MultibandParams p = neutralMb(); for (auto& b : p.bands) b = { true, -25.0f, 3.0f, 10.0f, 120.0f, 0.0f, 6.0f };
    MultibandCompressor mb; mb.prepare (FS); mb.setParams (p, true);
    DynamicEqBand d1, d2; d1.prepare (FS); d2.prepare (FS); DynEqParams q; q.thresholdDb = -40; d1.setParams (q, true); q.freq = 4000; d2.setParams (q, true);
    StereoProcessor sp; sp.prepare (FS); StereoParams s; s.width = 1.3f; s.bassMono = true; sp.setParams (s, true);
    auto L = noise (0.3, 480000, 2), R = L;
    const double t0 = nowSec();
    for (int pos = 0; pos < 480000; pos += 512) { const int n = std::min (512, 480000 - pos); d1.process (L.data() + pos, R.data() + pos, n); d2.process (L.data() + pos, R.data() + pos, n); mb.process (L.data() + pos, R.data() + pos, n); sp.process (L.data() + pos, R.data() + pos, n); }
    const double dt = nowSec() - t0;
    check (dt / 10.0 < 0.08, "T5 CPU: 2 dynamic EQ bands + 3-band compressor + stereo (stereo, 48 kHz)", fmt ("%.2f%% of one core (%.0fx realtime) on the build sandbox, -O2", 10.0 * dt, 10.0 / dt));
}

int main()
{
    std::printf ("CLEANMIX PRO - Stage 2: Dynamics & stereo tests\n\n");
    testCrossover(); testMultiband(); testDynamicEq(); testStereo(); testCpu();
    return finish ("Stage 2");
}
