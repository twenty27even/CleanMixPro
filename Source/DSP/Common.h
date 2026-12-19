#pragma once
// CLEANMIX PRO - shared DSP helpers (JUCE-free, header-only).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cmp
{
constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline double dbToLin (double db) noexcept  { return std::pow (10.0, db * 0.05); }
inline double linToDb (double lin) noexcept { return 20.0 * std::log10 (std::max (lin, 1.0e-12)); }

template <typename T>
constexpr T clampv (T v, T lo, T hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

// Anything below -480 dBFS is inaudible; flushing it to zero keeps IIR state out of the
// denormal range, where many CPUs slow down by 10-100x.
inline double flushDenormal (double x) noexcept { return std::abs (x) < 1.0e-24 ? 0.0 : x; }

// Control-rate chunk size: filter coefficients are recomputed every kChunk samples.
constexpr int kChunk = 16;
} // namespace cmp
