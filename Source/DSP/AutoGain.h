#pragma once
#include "Smoother.h"

namespace cmp
{
// Loudness-matching gain compensation. Compares the short-term power of the dry reference
// with the processed signal (400 ms window) and applies a slowly smoothed correction,
// limited to +/- maxCorrectionDb so it can never run away. Holds its value on silence.
class AutoGain
{
public:
    void prepare (double sampleRate, double windowMs = 400.0, double smoothMs = 150.0)
    {
        powCoef = std::exp (-1.0 / (0.001 * windowMs * sampleRate));
        gain.prepare (sampleRate, smoothMs);
        reset();
    }
    void reset() noexcept { pIn = pOut = 0.0; held = 1.0; gain.snap (1.0); untilUpdate = 0; }
    void setEnabled (bool e) noexcept { enabled = e; }
    void setMaxCorrectionDb (double d) noexcept { maxDb = d; }
    double currentGainDb() const noexcept { return linToDb (gain.value()); }

    // dry = reference signal, wet = processed signal (modified in place).
    void process (const float* dryL, const float* dryR, float* wetL, float* wetR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double xi = 0.5 * ((double) dryL[i] * dryL[i] + (double) dryR[i] * dryR[i]);
            const double xo = 0.5 * ((double) wetL[i] * wetL[i] + (double) wetR[i] * wetR[i]);
            pIn  = flushDenormal (powCoef * pIn  + (1.0 - powCoef) * xi);
            pOut = flushDenormal (powCoef * pOut + (1.0 - powCoef) * xo);
            if (--untilUpdate <= 0) { untilUpdate = kChunk; updateTarget(); }
            const double g = gain.next();
            wetL[i] = (float) (wetL[i] * g);
            wetR[i] = (float) (wetR[i] * g);
        }
    }

private:
    void updateTarget() noexcept
    {
        double target = 1.0;
        if (enabled)
        {
            if (pIn > 1.0e-9 && pOut > 1.0e-12)
                held = dbToLin (clampv (10.0 * std::log10 (pIn / pOut), -maxDb, maxDb));
            target = held;
        }
        gain.setTarget (target);
    }
    double powCoef = 0.999, pIn = 0, pOut = 0, held = 1.0, maxDb = 6.0;
    int untilUpdate = 0;
    bool enabled = true;
    Smoother gain;
};
} // namespace cmp
