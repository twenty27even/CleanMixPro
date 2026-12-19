#pragma once
#include "Common.h"

namespace cmp
{
// One-pole exponential parameter smoother. Usable per-sample (next) or at control rate (skip).
class Smoother
{
public:
    void prepare (double sampleRate, double timeMs) noexcept
    {
        decay = std::exp (-1.0 / (0.001 * timeMs * sampleRate));
    }
    void snap (double v) noexcept      { cur = tgt = v; }
    void setTarget (double t) noexcept { tgt = t; }
    double value() const noexcept      { return cur; }
    double target() const noexcept     { return tgt; }
    bool isSmoothing() const noexcept  { return cur != tgt; }

    double next() noexcept
    {
        if (cur == tgt) return cur;
        cur = tgt + (cur - tgt) * decay;
        settle();
        return cur;
    }
    // Advance n samples in one step (exact for a one-pole).
    double skip (int n) noexcept
    {
        if (cur == tgt) return cur;
        cur = tgt + (cur - tgt) * std::pow (decay, (double) n);
        settle();
        return cur;
    }

private:
    void settle() noexcept
    {
        if (std::abs (tgt - cur) <= 1.0e-9 * std::max (1.0, std::abs (tgt))) cur = tgt;
    }
    double cur = 0.0, tgt = 0.0, decay = 0.0;
};
} // namespace cmp
