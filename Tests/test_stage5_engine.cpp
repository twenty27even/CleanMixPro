// Stage 5 - Engine & mapping tests (JUCE-free): every control must change audio, presets, bypass, stability.
#include "TestUtil.h"
#include "Engine/Engine.h"
#include "Engine/Presets.h"

using namespace cmp; using namespace tu;
constexpr double FS = 48000.0;

struct Stereo { std::vector<float> L, R; };
static Stereo testSignal (int n, uint32_t seed = 1, bool bursty = false)
{
    Stereo s; s.L = noise (0.20, n, seed); s.R = noise (0.20, n, seed + 100);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / FS; const float a = (float) (0.15 * std::sin (kTwoPi * 300 * t) + 0.12 * std::sin (kTwoPi * 4500 * t) + 0.12 * std::sin (kTwoPi * 80 * t));
        const float b = (float) (0.15 * std::sin (kTwoPi * 300 * t + 1.0) + 0.12 * std::sin (kTwoPi * 4500 * t + 2.0) + 0.12 * std::sin (kTwoPi * 80 * t + 0.5));
        s.L[(size_t) i] += a; s.R[(size_t) i] += b;
    }
    if (bursty) for (int i = 0; i < n; ++i) { const float g = ((i / 7200) % 2) ? 0.01f : 1.0f; s.L[(size_t) i] *= g; s.R[(size_t) i] *= g; }   // 150 ms loud / 150 ms -40 dB
    return s;
}
static Stereo run (const ProSettings& p, const Stereo& in, bool autoGain, double outDb = 0.0, bool active = true, int block = 512)
{
    Engine e; e.prepare (FS); e.setConfig (buildConfig (p), true); e.setGlobal (active, autoGain, outDb, true);
    Stereo o = in; const int n = (int) o.L.size();
    for (int pos = 0; pos < n; pos += block) e.process (o.L.data() + pos, o.R.data() + pos, std::min (block, n - pos));
    return o;
}
static double diffRms (const Stereo& a, const Stereo& b)
{
    double s = 0; for (size_t i = 0; i < a.L.size(); ++i) { const double d1 = a.L[i] - b.L[i], d2 = a.R[i] - b.R[i]; s += d1 * d1 + d2 * d2; }
    return std::sqrt (s / (2.0 * a.L.size()));
}

// A baseline where every module is engaged, so that every single control has something to act on.
static ProSettings activeBaseline()
{
    const auto& L = ProLayout::get(); ProSettings p;
    p[L.hpfOn] = 1; p[L.hpfFreq] = 40; p[L.lpfOn] = 1; p[L.lpfFreq] = 16000;
    for (int i = 0; i < 8; ++i) { p[L.bandOn[i]] = 1; p[L.bandGain[i]] = (i % 2 ? -5.0f : 5.0f); }
    for (const DynIdx* d : { &L.mud, &L.harsh }) { p[d->on] = 1; p[d->thr] = -45; p[d->ratio] = 4; p[d->range] = 12; }
    for (int i = 0; i < 3; ++i) { p[L.mb[i].on] = 1; p[L.mb[i].thr] = -40; p[L.mb[i].ratio] = 4; }
    p[L.stWidth] = 150; p[L.stBassOn] = 1;
    return p;
}

static void testEveryControlWorks()
{
    const auto& l = ProLayout::get(); const auto in = testSignal (96000, 1, true);
    const ProSettings base = activeBaseline(); const Stereo ref = run (base, in, false);
    std::vector<std::string> dead; double weakest = 1e9; std::string weakId;
    for (int i = 0; i < l.count(); ++i)
    {
        const PSpec& sp = l.specs()[(size_t) i]; double best = 0;
        std::vector<float> variants;
        if (sp.kind == PKind::Bool) variants = { base[i] > 0.5f ? 0.0f : 1.0f };
        else if (sp.kind == PKind::Choice) { for (int c = 0; c <= (int) sp.max; ++c) if (c != (int) base[i]) variants.push_back ((float) c); }
        else variants = { sp.min, sp.max };
        for (float v : variants) { ProSettings q = base; q[i] = v; best = std::max (best, diffRms (ref, run (q, in, false))); }
        if (best < weakest) { weakest = best; weakId = sp.id; }
        if (best < 3e-5) dead.push_back (sp.id + fmt (" (%.2g)", best));
    }
    std::string list; for (auto& d : dead) list += d + " ";
    check (dead.empty(), fmt ("T1 Every one of the %d PRO parameters measurably changes the audio", l.count()),
           dead.empty() ? fmt ("smallest effect: %s = %.2g RMS (signal RMS ~0.3)", weakId.c_str(), weakest) : "NO EFFECT: " + list);
}

static void testNeutralAndBypass()
{
    const auto in = testSignal (48000); ProSettings neutral;
    const auto out = run (neutral, in, true);
    double m = 0; for (size_t i = 0; i < in.L.size(); ++i) m = std::max ({ m, (double) std::abs (out.L[i] - in.L[i]), (double) std::abs (out.R[i] - in.R[i]) });
    check (m < 2e-6, "T2a Default PRO settings are fully transparent", fmt ("max sample error %.3g", m));

    const auto proc = run (activeBaseline(), in, true, 0.0, false);   // processing OFF (bypassed from the start)
    double b = 0; for (size_t i = 0; i < in.L.size(); ++i) b = std::max (b, (double) std::abs (proc.L[i] - in.L[i]));
    check (b == 0.0, "T2b Process OFF returns the input bit-exactly, even with every module configured", fmt ("max difference %.3g", b));

    const auto g = run (neutral, in, false, -6.0);
    const double gdb = linToDb (rmsRange (g.L, 24000, 24000) / rmsRange (in.L, 24000, 24000));
    check (std::abs (gdb + 6.0) < 0.05, "T2c Output gain control is accurate", fmt ("-6 dB set, %.3f dB measured", gdb));
}

static void testSimpleMode()
{
    SimpleMacros m; m.strength = 0.0f; const auto in = testSignal (48000);
    const auto o0 = run (mapSimple (m), in, true);
    double e = 0; for (size_t i = 0; i < in.L.size(); ++i) e = std::max (e, (double) std::abs (o0.L[i] - in.L[i]));
    check (e < 2e-6, "T3a SIMPLE with strength 0% is transparent", fmt ("max error %.3g", e));

    auto totalCut = [&] (float strength) {   // sum of all real gain-reduction meters after 1.5 s
        SimpleMacros x; x.strength = strength; Engine e; e.prepare (FS); e.setConfig (buildConfig (mapSimple (x)), true); e.setGlobal (true, false, 0.0, true);
        auto o = testSignal (72000, 1); for (int pos = 0; pos < 72000; pos += 512) e.process (o.L.data() + pos, o.R.data() + pos, std::min (512, 72000 - pos));
        return -e.mudCutDb() - e.harshCutDb() + e.bandGrDb (0) + e.bandGrDb (1) + e.bandGrDb (2); };
    const double c0 = totalCut (0), c40 = totalCut (40), c70 = totalCut (70), c100 = totalCut (100);
    check (c0 == 0.0 && c40 > 0.5 && c70 > c40 && c100 > c70, "T3b Strength slider scales the amount of processing monotonically", fmt ("total gain reduction: 0%% -> %.2f, 40%% -> %.2f, 70%% -> %.2f, 100%% -> %.2f dB", c0, c40, c70, c100));
    SimpleMacros v; v.source = SrcVocal; const auto& L = ProLayout::get();
    check (mapSimple (v)[L.stWidth] == 100.0f && mapSimple (v)[L.hpfFreq] == 80.0f, "T3c Vocal source never widens and uses an 80 Hz high-pass", fmt ("width %.0f%%, HPF %.0f Hz", mapSimple (v)[L.stWidth], mapSimple (v)[L.hpfFreq]));
    SimpleMacros f = m; f.strength = 100; for (auto& x : f.amt) x = 100; f.source = SrcFullMix;
    check (mapSimple (f)[L.stWidth] <= 125.01f, "T3d Widening is capped at +25%", fmt ("max width %.1f%%", mapSimple (f)[L.stWidth]));

    // each module toggle matters
    int dead = 0;
    for (int k = 0; k < kNumModules; ++k)
    {
        SimpleMacros x; x.strength = 100; for (auto& q : x.amt) q = 100; SimpleMacros y = x; y.on[k] = false;
        const double d = diffRms (run (mapSimple (x), in, false), run (mapSimple (y), in, false));
        if (d < 1e-4) { ++dead; std::printf ("       module %d has no effect (%.3g)\n", k, d); }
    }
    check (dead == 0, "T3e All six SIMPLE module switches change the audio", fmt ("%d of 6 inactive", dead));
}

static void testPresets()
{
    const auto in = testSignal (6 * 48000, 5); bool ok = true; std::string detail;
    for (const auto& p : presets())
    {
        const auto o = run (mapSimple (p.macros), in, true, 0.0, true, 480);
        const double lv = linToDb (rmsRange (o.L, 5 * 48000, 48000) / rmsRange (in.L, 5 * 48000, 48000));
        const double ch = diffRms (o, in);
        const bool good = allFinite (o.L) && allFinite (o.R) && std::abs (lv) < 1.5 && ch > 1e-3 && maxAbs (o.L) < 2.0;
        ok = ok && good; detail += fmt ("%s: level %+.2f dB, change %.3f%s;  ", p.en, lv, ch, good ? "" : " <-- BAD");
    }
    check (ok, "T4 All 7 presets: finite, audibly active, loudness within +/-1.5 dB of the input (auto-gain)", detail);
}

static void testFuzzAndCpu()
{
    Rng r; r.s = 4242; const auto& l = ProLayout::get(); Engine e; e.prepare (FS);
    const auto in = testSignal (4096, 9); bool ok = true; double peak = 0;
    for (int it = 0; it < 500; ++it)
    {
        ProSettings p;
        for (int i = 0; i < l.count(); ++i)
        { const PSpec& s = l.specs()[(size_t) i]; float v = (float) (s.min + r.uni01() * (s.max - s.min)); if (s.kind != PKind::Float) v = std::floor (v + (s.kind == PKind::Bool ? 0.5f : 0.0f)); p[i] = std::min (v, s.max); }
        e.setConfig (buildConfig (p)); e.setGlobal (r.uni01() > 0.1, r.uni01() > 0.5, -24 + 36 * r.uni01());
        auto o = in; e.process (o.L.data(), o.R.data(), 4096); ok = ok && allFinite (o.L) && allFinite (o.R); peak = std::max (peak, maxAbs (o.L));
    }
    check (ok, "T5 Fuzz: 500 completely random full-parameter sets (all 79 controls) never produce NaN/Inf", fmt ("%d x 4096 samples, peak seen %.1f", 500, peak));

    SimpleMacros m; for (auto& a : m.amt) a = 100; m.strength = 100;
    auto sig = testSignal (480000, 3); Engine e2; e2.prepare (FS); e2.setConfig (buildConfig (mapSimple (m)), true);
    const double t0 = nowSec(); for (int pos = 0; pos < 480000; pos += 512) e2.process (sig.L.data() + pos, sig.R.data() + pos, std::min (512, 480000 - pos)); const double dt = nowSec() - t0;
    check (dt / 10.0 < 0.08, "T6 CPU: whole chain, every SIMPLE module at 100%", fmt ("%.2f%% of one core (%.0fx realtime) on the build sandbox, -O2", 10.0 * dt, 10.0 / dt));
}

int main()
{
    std::printf ("CLEANMIX PRO - Engine / mapping tests\n\n");
    testEveryControlWorks(); testNeutralAndBypass(); testSimpleMode(); testPresets(); testFuzzAndCpu();
    return finish ("Engine");
}
