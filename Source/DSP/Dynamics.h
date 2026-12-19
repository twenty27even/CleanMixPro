#pragma once
#include "Smoother.h"
#include "Biquad.h"

namespace cmp
{
// Static gain computer with soft knee. Returns gain reduction in dB (>= 0) for a level in dB.
inline double gainReductionDb (double levelDb, double thresholdDb, double ratio, double kneeDb) noexcept
{
    const double over = levelDb - thresholdDb, slope = 1.0 - 1.0 / std::max (ratio, 1.0);
    if (2.0 * over <= -kneeDb) return 0.0;
    if (kneeDb > 0.0 && 2.0 * over < kneeDb) { const double t = over + 0.5 * kneeDb; return slope * t * t / (2.0 * kneeDb); }
    return over * slope;
}

inline double msToCoef (double ms, double fs) noexcept { return std::exp (-1.0 / (std::max (ms, 0.01) * 0.001 * fs)); }
constexpr double kDbToNeper = 0.115129254649702284;   // ln(10)/20

// Peak envelope detector: instant attack, 10 ms release. Mono-linked across both channels.
struct PeakDetector
{
    void prepare (double fs) { rel = msToCoef (10.0, fs); env = 0; }
    double process (double a) noexcept { env = flushDenormal (std::max (a, env * rel)); return env; }
    double env = 0, rel = 0.999;
};

// ---------------------------------------------------------------------------------------------
struct CompParams
{
    bool  enabled = true;
    float thresholdDb = -18.0f, ratio = 2.0f, attackMs = 20.0f, releaseMs = 150.0f, kneeDb = 6.0f, makeupDb = 0.0f;
};

// Feed-forward, stereo-linked compressor operating in the dB domain (attack/release on gain reduction).
// Zero latency. Used per band inside MultibandCompressor.
class Compressor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; det.prepare (fs); enableMix.prepare (fs, 10.0); makeup.prepare (fs, 20.0);
        setParams (p, true); reset();
    }
    void reset() noexcept { det.env = 0; gr = 0; meter = 0; }
    void setParams (const CompParams& np, bool snap = false)
    {
        p = np; att = msToCoef (p.attackMs, fs); rel = msToCoef (p.releaseMs, fs);
        enableMix.setTarget (p.enabled ? 1.0 : 0.0); makeup.setTarget (p.enabled ? p.makeupDb : 0.0);
        if (snap) { enableMix.snap (enableMix.target()); makeup.snap (makeup.target()); }
    }
    double grDb() const noexcept { return meter; }

    void processSample (double& l, double& r) noexcept
    {
        const double e = enableMix.next(), mk = makeup.next();
        if (e == 0.0 && enableMix.target() == 0.0) { det.env = 0; gr = 0; meter = 0; return; }
        const double env = det.process (std::max (std::abs (l), std::abs (r)));
        const double xDb = env > 1.0e-9 ? 20.0 * std::log10 (env) : -180.0;
        const double target = gainReductionDb (xDb, p.thresholdDb, p.ratio, p.kneeDb);
        gr = flushDenormal (gr + (1.0 - (target > gr ? att : rel)) * (target - gr));
        meter = gr * e;
        const double gDb = -meter + mk;
        if (gDb != 0.0) { const double g = std::exp (gDb * kDbToNeper); l *= g; r *= g; }
    }
private:
    CompParams p; double fs = 48000, att = 0.99, rel = 0.999, gr = 0, meter = 0;
    PeakDetector det; Smoother enableMix, makeup;
};

// ---------------------------------------------------------------------------------------------
enum class DynMode { Cut, Boost };

struct DynEqParams
{
    bool enabled = true; DynMode mode = DynMode::Cut;
    float freq = 300.0f, q = 1.5f, staticGainDb = 0.0f;
    float thresholdDb = -30.0f, ratio = 2.0f, attackMs = 10.0f, releaseMs = 120.0f, rangeDb = 6.0f, kneeDb = 6.0f;
};

// Dynamic EQ band: a bell filter whose gain follows the level of the band it sits on.
// Detector = band-pass at the band's own frequency/Q (so it only reacts to that region).
// Cut: bell is lowered when the band gets loud (de-mud, de-harsh). Boost: bell rises with level.
class DynamicEqBand
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; det.prepare (fs); enableMix.prepare (fs, 10.0);
        setParams (p, true); reset();
    }
    void reset() noexcept { bpL.reset(); bpR.reset(); pkL.reset(); pkR.reset(); det.env = 0; gr = 0; dyn = 0; untilUpdate = 0; }
    void setParams (const DynEqParams& np, bool snap = false)
    {
        p = np; att = msToCoef (p.attackMs, fs); rel = msToCoef (p.releaseMs, fs);
        enableMix.setTarget (p.enabled ? 1.0 : 0.0);
        if (snap) enableMix.snap (enableMix.target());
    }
    double dynamicGainDb() const noexcept { return dyn; }   // current dynamic part (meter / tests)

    void process (float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R[i], e = enableMix.next();
            if (e == 0.0 && enableMix.target() == 0.0) { reset(); continue; }
            if (--untilUpdate <= 0) { untilUpdate = kChunk; updateFilters(); }
            const double lvl = det.process (std::max (std::abs (bpL.process (xl)), std::abs (bpR.process (xr))));
            const double xDb = lvl > 1.0e-9 ? 20.0 * std::log10 (lvl) : -180.0;
            const double target = std::min (gainReductionDb (xDb, p.thresholdDb, p.ratio, p.kneeDb), (double) p.rangeDb);
            gr = flushDenormal (gr + (1.0 - (target > gr ? att : rel)) * (target - gr));
            dyn = (p.mode == DynMode::Cut ? -gr : gr) * e;
            const double yl = pkL.process (xl), yr = pkR.process (xr);
            L[i] = (float) (xl + e * (yl - xl));
            R[i] = (float) (xr + e * (yr - xr));
        }
    }
private:
    void updateFilters() noexcept
    {
        const double f = clampv<double> (p.freq, 20.0, 0.45 * fs), q = clampv<double> (p.q, 0.1, 20.0);
        const BiquadCoeffs bp = makeBiquad (FilterType::BandPass, fs, f, q, 0.0);
        const BiquadCoeffs pk = makeBiquad (FilterType::Peak, fs, f, q, clampv ((double) p.staticGainDb + dyn, -36.0, 36.0));
        bpL.setCoeffs (bp); bpR.setCoeffs (bp); pkL.setCoeffs (pk); pkR.setCoeffs (pk);
    }
    DynEqParams p; double fs = 48000, att = 0.99, rel = 0.999, gr = 0, dyn = 0;
    int untilUpdate = 0;
    PeakDetector det; Smoother enableMix; Biquad bpL, bpR, pkL, pkR;
};
} // namespace cmp
