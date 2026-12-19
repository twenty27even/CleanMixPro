#pragma once
// Minimal test harness + synthetic signal helpers (no external dependencies).
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>
#include "DSP/Common.h"

namespace tu
{
inline int& passCount() { static int n = 0; return n; }
inline int& failCount() { static int n = 0; return n; }

inline std::string fmt (const char* f, ...)
{
    char buf[512]; va_list a; va_start (a, f); vsnprintf (buf, sizeof buf, f, a); va_end (a); return buf;
}
inline void check (bool ok, const std::string& name, const std::string& detail)
{
    (ok ? passCount() : failCount())++;
    std::printf ("[%s] %s\n       %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
}
inline int finish (const char* suite)
{
    std::printf ("\n==== %s: %d passed, %d failed ====\n", suite, passCount(), failCount());
    return failCount() == 0 ? 0 : 1;
}

struct Rng   // deterministic LCG, uniform in [-1, 1)
{
    uint32_t s = 12345u;
    float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) * (1.0f / 8388608.0f) - 1.0f; }
    double uni01() { return 0.5 * (next() + 1.0); }
};

inline std::vector<float> sine (double f, double amp, int n, double fs = 48000.0)
{
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (amp * std::sin (cmp::kTwoPi * f * i / fs));
    return x;
}
inline std::vector<float> noise (double amp, int n, uint32_t seed = 1)
{
    Rng r; r.s = seed; std::vector<float> x ((size_t) n);
    for (auto& v : x) v = (float) amp * r.next();
    return x;
}
inline double rmsRange (const std::vector<float>& x, int from, int len)
{
    double s = 0; for (int i = from; i < from + len; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (s / len);
}
inline double maxAbs (const std::vector<float>& x, int from = 0)
{
    double m = 0; for (size_t i = (size_t) from; i < x.size(); ++i) m = std::max (m, (double) std::abs (x[i])); return m;
}
inline double maxStep (const std::vector<float>& x, int from = 1)
{
    double m = 0; for (size_t i = (size_t) from; i < x.size(); ++i) m = std::max (m, (double) std::abs (x[i] - x[i - 1])); return m;
}
inline bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}
// Whole-number-of-cycles window length for a clean RMS measurement of a sine.
inline int cycleWindow (double f, double fs = 48000.0)
{
    const double cycles = std::max (20.0, std::floor (f * 0.5));
    return (int) std::lround (cycles * fs / f);
}
inline double nowSec()
{
    using namespace std::chrono;
    return duration<double> (steady_clock::now().time_since_epoch()).count();
}
} // namespace tu
