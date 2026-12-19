#pragma once
#include <vector>
#include "SimpleMapping.h"

namespace cmp
{
struct Preset { const char* en; const char* ru; SimpleMacros macros; };

inline SimpleMacros mk (int src, float strength, float eq, float mud, float bass, float harsh, float dyn, float st)
{
    SimpleMacros m; m.source = src; m.strength = strength;
    const float a[kNumModules] = { eq, mud, bass, harsh, dyn, st };
    for (int i = 0; i < kNumModules; ++i) { m.amt[i] = a[i]; m.on[i] = a[i] > 0.0f; }
    return m;
}

// Starting points, not fixed processing: every preset just sets the SIMPLE macros (and seeds PRO from them).
inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = {
        { "Clean Trap Beat",   "Чистый трэп-бит",     mk (SrcBeat,    70, 60, 65, 70, 35, 40, 40) },
        { "Melodic Rap",       "Мелодик-рэп",         mk (SrcFullMix, 65, 55, 50, 50, 55, 45, 50) },
        { "Vocal Clarity",     "Чистота вокала",      mk (SrcVocal,   70, 70, 60,  0, 60, 50,  0) },
        { "Dark Atmospheric",  "Тёмная атмосфера",    mk (SrcFullMix, 60, 40, 35, 40, 20, 30, 70) },
        { "Punchy Drums",      "Панчевые барабаны",   mk (SrcBeat,    70, 50, 55, 60, 30, 25, 30) },
        { "Clean Bass",        "Чистый бас",          mk (SrcBeat,    75, 60, 70, 85,  0, 20, 20) },
        { "Gentle Master",     "Мягкий мастер",       mk (SrcMaster,  50, 40, 30, 40, 30, 30, 25) },
    };
    return p;
}
} // namespace cmp
