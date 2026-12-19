#pragma once
#include <array>
#include "Biquad.h"
#include "Smoother.h"

namespace cmp
{
struct StereoParams
{
    float width = 1.0f;          // 0 = mono, 1 = unchanged, up to 2 (conservative UI limit: 1.5)
    float midGainDb = 0.0f, sideGainDb = 0.0f;
    bool  bassMono = false;      // remove side content below bassMonoFreq (LR4 high-pass on the side signal)
    float bassMonoFreq = 120.0f;
};

// Mid/Side width control. Only the SIDE signal is ever modified by width / bass-mono, so the mono
// fold-down (L+R) is exactly preserved: width changes can never cause mono cancellation.
class StereoProcessor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; width.prepare (fs, 20.0); mid.prepare (fs, 20.0); side.prepare (fs, 20.0); bm.prepare (fs, 15.0);
        setParams (StereoParams{}, true); reset();
    }
    void reset() noexcept { for (auto& b : hp) b.reset(); }
    void setParams (const StereoParams& p, bool snap = false)
    {
        width.setTarget (clampv<double> (p.width, 0.0, 2.0));
        mid.setTarget (dbToLin (clampv<double> (p.midGainDb, -24.0, 24.0)));
        side.setTarget (dbToLin (clampv<double> (p.sideGainDb, -24.0, 24.0)));
        bm.setTarget (p.bassMono ? 1.0 : 0.0);
        const BiquadCoeffs c = makeBiquad (FilterType::HighPass, fs, clampv<double> (p.bassMonoFreq, 20.0, 400.0), 0.70710678118654752, 0.0);
        for (auto& b : hp) b.setCoeffs (c);
        if (snap) { width.snap (width.target()); mid.snap (mid.target()); side.snap (side.target()); bm.snap (bm.target()); }
    }
    void process (float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double l = L[i], r = R[i];
            double m = 0.5 * (l + r), s = 0.5 * (l - r);
            const double b = bm.next();
            if (b > 0.0 || bm.target() > 0.0) { const double h = hp[1].process (hp[0].process (s)); s += b * (h - s); }
            else { hp[0].reset(); hp[1].reset(); }
            m *= mid.next(); s *= side.next() * width.next();
            L[i] = (float) (m + s); R[i] = (float) (m - s);
        }
    }
private:
    double fs = 48000; Smoother width, mid, side, bm; std::array<Biquad, 2> hp;
};

// Stereo analysis helpers (used by the meters and the smart engine).
inline double stereoCorrelation (const float* L, const float* R, int n) noexcept
{
    double sl = 0, sr = 0, slr = 0;
    for (int i = 0; i < n; ++i) { sl += (double) L[i] * L[i]; sr += (double) R[i] * R[i]; slr += (double) L[i] * R[i]; }
    return (sl > 0 && sr > 0) ? slr / std::sqrt (sl * sr) : 1.0;
}
} // namespace cmp
