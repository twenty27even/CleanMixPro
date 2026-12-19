#pragma once
#include "Common.h"

namespace cmp
{
// Click-free bypass: linear crossfade between dry reference and processed signal.
// Linear (constant-gain) is the right law because dry and wet are highly correlated.
class BypassFader
{
public:
    void prepare (double sampleRate, double fadeMs = 15.0) { step = 1.0 / (0.001 * fadeMs * sampleRate); }
    void snap (bool bypassed) noexcept { target = cur = bypassed ? 0.0 : 1.0; }
    void setBypassed (bool b) noexcept { target = b ? 0.0 : 1.0; }
    bool isFullyBypassed() const noexcept { return cur == 0.0 && target == 0.0; }

    void process (const float* dryL, const float* dryR, float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (cur != target)
            {
                cur += (target > cur) ? step : -step;
                if (std::abs (cur - target) < step) cur = target;
            }
            L[i] = (float) (dryL[i] + cur * ((double) L[i] - dryL[i]));
            R[i] = (float) (dryR[i] + cur * ((double) R[i] - dryR[i]));
        }
    }
private:
    double step = 0.001, cur = 1.0, target = 1.0;
};
} // namespace cmp
