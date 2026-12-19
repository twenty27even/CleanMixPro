#pragma once
#include <array>
#include "Dynamics.h"

namespace cmp
{
// 3-band Linkwitz-Riley (LR4) crossover. Low band is phase-aligned with an all-pass at the upper
// crossover, so the three bands sum back to a flat magnitude response (all-pass overall).
class Crossover3
{
public:
    struct Bands { double l[3], r[3]; };

    void prepare (double sampleRate)
    {
        fs = sampleRate; f1.prepare (fs, 30.0); f2.prepare (fs, 30.0);
        setFreqs (200.0, 3000.0, true); reset();
    }
    void reset() noexcept { for (auto& ch : st) { for (auto* arr : { &ch.lp1, &ch.hp1, &ch.lp2, &ch.hp2 }) for (auto& b : *arr) b.reset(); ch.ap.reset(); } untilUpdate = 0; }

    void setFreqs (double a, double b, bool snap = false)
    {
        a = clampv (a, 30.0, 0.30 * fs); b = clampv (b, a * 1.5, 0.45 * fs);
        f1.setTarget (std::log2 (a)); f2.setTarget (std::log2 (b));
        if (snap) { f1.snap (f1.target()); f2.snap (f2.target()); dirty = true; }
    }

    Bands split (double l, double r) noexcept
    {
        if (--untilUpdate <= 0) { untilUpdate = kChunk; updateControl(); }
        Bands o; 
        const double in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            auto& s = st[(size_t) c];
            double lo = in[c], rest = in[c];
            lo   = s.lp1[1].process (s.lp1[0].process (lo));
            rest = s.hp1[1].process (s.hp1[0].process (rest));
            double mid = s.lp2[1].process (s.lp2[0].process (rest));
            double hi  = s.hp2[1].process (s.hp2[0].process (rest));
            lo = s.ap.process (lo);
            (c == 0 ? o.l : o.r)[0] = lo; (c == 0 ? o.l : o.r)[1] = mid; (c == 0 ? o.l : o.r)[2] = hi;
        }
        return o;
    }
private:
    struct Chan { std::array<Biquad, 2> lp1, hp1, lp2, hp2; Biquad ap; };
    void updateControl() noexcept
    {
        const bool moving = f1.isSmoothing() || f2.isSmoothing();
        if (moving) { f1.skip (kChunk); f2.skip (kChunk); }
        if (! (moving || dirty)) return;
        dirty = false;
        constexpr double q = 0.70710678118654752;
        const double a = std::exp2 (f1.value()), b = std::exp2 (f2.value());
        const BiquadCoeffs lp1 = makeBiquad (FilterType::LowPass, fs, a, q, 0), hp1 = makeBiquad (FilterType::HighPass, fs, a, q, 0);
        const BiquadCoeffs lp2 = makeBiquad (FilterType::LowPass, fs, b, q, 0), hp2 = makeBiquad (FilterType::HighPass, fs, b, q, 0);
        const BiquadCoeffs ap  = makeBiquad (FilterType::AllPass, fs, b, q, 0);
        for (auto& ch : st)
        {
            for (auto& x : ch.lp1) x.setCoeffs (lp1);
            for (auto& x : ch.hp1) x.setCoeffs (hp1);
            for (auto& x : ch.lp2) x.setCoeffs (lp2);
            for (auto& x : ch.hp2) x.setCoeffs (hp2);
            ch.ap.setCoeffs (ap);
        }
    }
    double fs = 48000; int untilUpdate = 0; bool dirty = true;
    Smoother f1, f2; std::array<Chan, 2> st;
};

struct MultibandParams
{
    float xover1 = 200.0f, xover2 = 3000.0f;
    std::array<CompParams, 3> bands;
};

class MultibandCompressor
{
public:
    void prepare (double sampleRate) { xo.prepare (sampleRate); for (auto& c : comp) c.prepare (sampleRate); active.prepare (sampleRate, 10.0); setParams (MultibandParams{}, true); }
    void reset() noexcept { xo.reset(); for (auto& c : comp) c.reset(); }
    void setParams (const MultibandParams& p, bool snap = false)
    {
        xo.setFreqs (p.xover1, p.xover2, snap);
        bool any = false;
        for (size_t i = 0; i < 3; ++i) { comp[i].setParams (p.bands[i], snap); any = any || p.bands[i].enabled; }
        active.setTarget (any ? 1.0 : 0.0);
        if (snap) active.snap (active.target());
    }
    double grDb (int band) const noexcept { return comp[(size_t) band].grDb(); }

    // With every band off the crossover is skipped entirely (crossfaded), so an unused module adds no phase shift.
    void process (float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = active.next();
            if (a == 0.0 && active.target() == 0.0) { if (! idle) { xo.reset(); for (auto& c : comp) c.reset(); idle = true; } continue; }
            idle = false;
            auto b = xo.split (L[i], R[i]);
            double outL = 0, outR = 0;
            for (size_t k = 0; k < 3; ++k) { comp[k].processSample (b.l[k], b.r[k]); outL += b.l[k]; outR += b.r[k]; }
            L[i] = (float) (L[i] + a * (outL - L[i])); R[i] = (float) (R[i] + a * (outR - R[i]));
        }
    }
private:
    Crossover3 xo; std::array<Compressor, 3> comp; Smoother active; bool idle = false;
};
} // namespace cmp
