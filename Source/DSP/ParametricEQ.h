#pragma once
#include <array>
#include "CutFilter.h"

namespace cmp
{
struct EqBandParams
{
    bool       enabled = true;
    FilterType type    = FilterType::Peak;
    float      freq    = 1000.0f;
    float      q       = 1.0f;
    float      gainDb  = 0.0f;
};

// One EQ band, stereo (dual-mono). Frequency (log domain), Q and gain are smoothed;
// enabling/disabling crossfades, so no parameter change can click.
class EqBand
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        freqLog.prepare (fs, 20.0); q.prepare (fs, 20.0); gain.prepare (fs, 20.0); mix.prepare (fs, 10.0);
        setParams (params, true);
        reset();
    }
    void reset() noexcept { bq[0].reset(); bq[1].reset(); untilUpdate = 0; }

    void setParams (const EqBandParams& p, bool snap = false)
    {
        if (p.type != params.type) dirty = true;
        params = p;
        freqLog.setTarget (std::log2 (clampv<double> (p.freq, 10.0, 0.49 * fs)));
        q.setTarget (clampv<double> (p.q, 0.05, 30.0));
        gain.setTarget (clampv<double> (p.gainDb, -30.0, 30.0));
        mix.setTarget (p.enabled ? 1.0 : 0.0);
        if (snap)
        {
            freqLog.snap (freqLog.target()); q.snap (q.target()); gain.snap (gain.target()); mix.snap (mix.target());
            dirty = true;
        }
    }

    void process (float* L, float* R, int n) noexcept
    {
        int pos = 0;
        while (pos < n)
        {
            if (untilUpdate == 0) { updateControl(); untilUpdate = kChunk; }
            const int todo = std::min (n - pos, untilUpdate);
            run (L + pos, R + pos, todo);
            pos += todo; untilUpdate -= todo;
        }
    }

    BiquadCoeffs targetCoeffs (double fsOverride = 0.0) const
    {
        const double f = fsOverride > 0 ? fsOverride : fs;
        return makeBiquad (params.type, f, params.freq, params.q, params.gainDb);
    }

private:
    void updateControl() noexcept
    {
        const bool moving = freqLog.isSmoothing() || q.isSmoothing() || gain.isSmoothing();
        if (moving) { freqLog.skip (kChunk); q.skip (kChunk); gain.skip (kChunk); }
        if (! (moving || dirty)) return;
        dirty = false;
        const BiquadCoeffs c = makeBiquad (params.type, fs, std::exp2 (freqLog.value()), q.value(), gain.value());
        bq[0].setCoeffs (c); bq[1].setCoeffs (c);
    }

    void run (float* L, float* R, int n) noexcept
    {
        if (mix.value() == 0.0 && mix.target() == 0.0) { bq[0].reset(); bq[1].reset(); return; }
        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R[i];
            const double yl = bq[0].process (xl), yr = bq[1].process (xr);
            const double m = mix.next();
            L[i] = (float) (xl + m * (yl - xl));
            R[i] = (float) (xr + m * (yr - xr));
        }
    }

    EqBandParams params;
    double fs = 48000.0;
    int untilUpdate = 0;
    bool dirty = true;
    Smoother freqLog, q, gain, mix;
    std::array<Biquad, 2> bq;
};

struct CutParams { bool enabled = false; float freq = 80.0f; int slopeDb = 12; };

struct ParametricEQParams
{
    static constexpr int kNumBands = 8;
    CutParams hpf { false, 30.0f, 12 };
    CutParams lpf { false, 18000.0f, 12 };
    std::array<EqBandParams, kNumBands> bands;

    ParametricEQParams()
    {
        const float f[kNumBands] = { 60, 150, 400, 1000, 2500, 5000, 10000, 14000 };
        for (int i = 0; i < kNumBands; ++i) { bands[(size_t) i].freq = f[i]; bands[(size_t) i].q = 1.0f; }
        bands[0].type = FilterType::LowShelf; bands[0].q = 0.707f;
        bands[kNumBands - 1].type = FilterType::HighShelf; bands[kNumBands - 1].q = 0.707f;
    }
};

// HPF -> 8 bands -> LPF. Zero latency (minimum-phase IIR).
class ParametricEQ
{
public:
    ParametricEQ() : hpf (CutFilter::Kind::HighPass), lpf (CutFilter::Kind::LowPass) {}

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        hpf.prepare (fs); lpf.prepare (fs);
        for (auto& b : bands) b.prepare (fs);
        setParams (ParametricEQParams{}, true);
    }
    void reset() noexcept { hpf.reset(); lpf.reset(); for (auto& b : bands) b.reset(); }

    void setParams (const ParametricEQParams& p, bool snap = false)
    {
        hpf.set (p.hpf.enabled, p.hpf.freq, p.hpf.slopeDb, snap);
        lpf.set (p.lpf.enabled, p.lpf.freq, p.lpf.slopeDb, snap);
        for (size_t i = 0; i < bands.size(); ++i) bands[i].setParams (p.bands[i], snap);
    }

    void process (float* L, float* R, int n) noexcept
    {
        hpf.process (L, R, n);
        for (auto& b : bands) b.process (L, R, n);
        lpf.process (L, R, n);
    }

    // Analytic combined magnitude response of a parameter set (drives the UI curve; tested vs real audio).
    static double responseDb (const ParametricEQParams& p, double fs, double f)
    {
        double db = 0.0;
        if (p.hpf.enabled) db += CutFilter::responseDb (CutFilter::Kind::HighPass, fs, f, p.hpf.freq, p.hpf.slopeDb);
        if (p.lpf.enabled) db += CutFilter::responseDb (CutFilter::Kind::LowPass,  fs, f, p.lpf.freq, p.lpf.slopeDb);
        for (const auto& b : p.bands)
            if (b.enabled) db += biquadMagnitudeDb (makeBiquad (b.type, fs, b.freq, b.q, clampv<double> (b.gainDb, -30, 30)), fs, f);
        return db;
    }

private:
    double fs = 48000.0;
    CutFilter hpf, lpf;
    std::array<EqBand, ParametricEQParams::kNumBands> bands;
};
} // namespace cmp
