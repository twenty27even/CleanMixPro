#pragma once
#include <array>
#include "Biquad.h"
#include "Smoother.h"

namespace cmp
{
// High-pass / low-pass Butterworth filter, 12/24/36/48 dB per octave (1-4 cascaded biquads).
// Cutoff is smoothed; enable/disable is a short crossfade, so toggling never clicks.
class CutFilter
{
public:
    enum class Kind { HighPass, LowPass };
    static constexpr int kMaxSections = 4;

    explicit CutFilter (Kind k) : kind (k) {}

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        freqLog.prepare (fs, 20.0);
        mix.prepare (fs, 10.0);
        set (false, kind == Kind::HighPass ? 30.0 : 18000.0, 12, true);
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : bq) for (auto& b : ch) b.reset();
        untilUpdate = 0;
    }

    void set (bool enabled, double freq, int slopeDb, bool snap = false)
    {
        const int s = clampv ((slopeDb + 6) / 12, 1, kMaxSections);   // 12->1 ... 48->4
        if (s != sections) { sections = s; dirty = true; }
        freqLog.setTarget (std::log2 (clampv (freq, 10.0, 0.49 * fs)));
        mix.setTarget (enabled ? 1.0 : 0.0);
        if (snap) { freqLog.snap (freqLog.target()); mix.snap (mix.target()); dirty = true; }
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

    static double sectionQ (int sectionIndex, int numSections) noexcept   // Butterworth poles
    {
        const int order = 2 * numSections;
        return 1.0 / (2.0 * std::cos (kPi * (2 * sectionIndex + 1) / (2.0 * order)));
    }

    // Analytic magnitude response (for the UI curve and for tests).
    static double responseDb (Kind kind, double fs, double f, double freq, int slopeDb)
    {
        const int s = clampv ((slopeDb + 6) / 12, 1, kMaxSections);
        double db = 0.0;
        for (int i = 0; i < s; ++i)
            db += biquadMagnitudeDb (makeBiquad (kind == Kind::HighPass ? FilterType::HighPass : FilterType::LowPass,
                                                 fs, freq, sectionQ (i, s), 0.0), fs, f);
        return db;
    }

private:
    void updateControl() noexcept
    {
        const bool moving = freqLog.isSmoothing();
        if (moving) freqLog.skip (kChunk);
        if (! (moving || dirty)) return;
        dirty = false;
        const double f = std::exp2 (freqLog.value());
        for (int i = 0; i < kMaxSections; ++i)
        {
            const BiquadCoeffs c = (i < sections)
                ? makeBiquad (kind == Kind::HighPass ? FilterType::HighPass : FilterType::LowPass, fs, f, sectionQ (i, sections), 0.0)
                : BiquadCoeffs{};
            bq[0][(size_t) i].setCoeffs (c);
            bq[1][(size_t) i].setCoeffs (c);
        }
    }

    void run (float* L, float* R, int n) noexcept
    {
        if (mix.value() == 0.0 && mix.target() == 0.0)
        {
            for (auto& ch : bq) for (auto& b : ch) b.reset();
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R[i];
            double yl = xl, yr = xr;
            for (int s = 0; s < sections; ++s) { yl = bq[0][(size_t) s].process (yl); yr = bq[1][(size_t) s].process (yr); }
            const double m = mix.next();
            L[i] = (float) (xl + m * (yl - xl));
            R[i] = (float) (xr + m * (yr - xr));
        }
    }

    Kind kind;
    double fs = 48000.0;
    int sections = 1, untilUpdate = 0;
    bool dirty = true;
    Smoother freqLog, mix;
    std::array<std::array<Biquad, kMaxSections>, 2> bq;
};
} // namespace cmp
