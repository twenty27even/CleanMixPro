#pragma once
// SIMPLE mode: six macro modules + strength + source  ->  a full ProSettings (conservative by design).
#include <algorithm>
#include "ProParams.h"

namespace cmp
{
enum Source { SrcBeat = 0, SrcVocal, SrcFullMix, SrcMaster };
enum Module { ModEq = 0, ModMud, ModBass, ModHarsh, ModDynamics, ModStereo, kNumModules };

struct SimpleMacros
{
    float strength = 75.0f;                                       // 0..100 %
    int   source = SrcFullMix;
    bool  on[kNumModules]  = { true, true, true, true, true, true };
    float amt[kNumModules] = { 65, 50, 70, 40, 60, 80 };          // 0..100 % (defaults from the design mock-up)
};

struct SourceProfile { float hpf, mudFreq, harshFreq, scale, widthAllowed; };
inline SourceProfile sourceProfile (int s)
{
    switch (s)
    {
        case SrcBeat:   return { 25.0f, 280.0f, 4500.0f, 1.0f, 1.0f };
        case SrcVocal:  return { 80.0f, 250.0f, 5500.0f, 1.0f, 0.0f };   // never widen a lead vocal
        case SrcMaster: return { 20.0f, 300.0f, 4500.0f, 0.6f, 0.4f };   // gentler on a master
        default:        return { 22.0f, 300.0f, 4500.0f, 1.0f, 1.0f };
    }
}

inline ProSettings mapSimple (const SimpleMacros& m)
{
    const auto& L = ProLayout::get(); ProSettings p;
    const SourceProfile sp = sourceProfile (m.source);
    float k[kNumModules];
    for (int i = 0; i < kNumModules; ++i)
        k[i] = m.on[i] ? std::clamp (m.amt[i] / 100.0f, 0.0f, 1.0f) * std::clamp (m.strength / 100.0f, 0.0f, 1.0f) * sp.scale : 0.0f;

    // EQ CLEAN: subsonic high-pass + a very gentle low-mid dip
    p[L.hpfOn] = k[ModEq] > 0.02f; p[L.hpfFreq] = sp.hpf; p[L.hpfSlope] = 0;
    p[L.bandGain[2]] = -2.0f * k[ModEq]; p[L.bandFreq[2]] = 400.0f; p[L.bandQ[2]] = 0.8f; p[L.bandOn[2]] = 1;

    // MUD CONTROL: dynamic cut that only works when the mud region gets loud
    p[L.mud.on] = k[ModMud] > 0.02f; p[L.mud.freq] = sp.mudFreq; p[L.mud.q] = 1.2f;
    p[L.mud.thr] = -22.0f - 12.0f * k[ModMud]; p[L.mud.ratio] = 1.5f + 2.0f * k[ModMud];
    p[L.mud.att] = 15; p[L.mud.rel] = 150; p[L.mud.range] = 2.0f + 6.0f * k[ModMud];

    // HARSHNESS: dynamic cut in the presence/sibilance area
    p[L.harsh.on] = k[ModHarsh] > 0.02f; p[L.harsh.freq] = sp.harshFreq; p[L.harsh.q] = 1.0f;
    p[L.harsh.thr] = -24.0f - 12.0f * k[ModHarsh]; p[L.harsh.ratio] = 1.5f + 2.0f * k[ModHarsh];
    p[L.harsh.att] = 3; p[L.harsh.rel] = 80; p[L.harsh.range] = 1.5f + 5.0f * k[ModHarsh];

    // BASS CONTROL: low band of the multiband compressor;  DYNAMICS: mid + high bands
    p[L.mbX1] = 150; p[L.mbX2] = 3500;
    p[L.mb[0].on] = k[ModBass] > 0.02f; p[L.mb[0].thr] = -14.0f - 14.0f * k[ModBass]; p[L.mb[0].ratio] = 1.5f + 2.5f * k[ModBass];
    p[L.mb[0].att] = 30; p[L.mb[0].rel] = 160; p[L.mb[0].makeup] = 0;
    const bool dynOn = k[ModDynamics] > 0.02f;
    for (int i = 1; i < 3; ++i)
    {
        p[L.mb[i].on] = dynOn; p[L.mb[i].thr] = -16.0f - 10.0f * k[ModDynamics]; p[L.mb[i].ratio] = 1.3f + 1.7f * k[ModDynamics];
        p[L.mb[i].att] = i == 1 ? 20.0f : 10.0f; p[L.mb[i].rel] = i == 1 ? 180.0f : 120.0f; p[L.mb[i].makeup] = 0;
    }

    // STEREO: widening capped at +25 % and only where it is safe; bass always mono when active
    p[L.stWidth] = 100.0f + 25.0f * k[ModStereo] * sp.widthAllowed;
    p[L.stBassOn] = k[ModStereo] > 0.15f; p[L.stBassFreq] = 120;
    return p;
}

// Human-readable summary of what SIMPLE mode is actually doing (used by the UI checklist).
struct SummaryLine { Module module; bool active; float amount; };
inline std::array<SummaryLine, kNumModules> summarise (const SimpleMacros& m)
{
    std::array<SummaryLine, kNumModules> r {};
    const float sc = sourceProfile (m.source).scale;
    for (int i = 0; i < kNumModules; ++i)
    {
        const float k = m.on[i] ? m.amt[i] / 100.0f * m.strength / 100.0f * sc : 0.0f;
        r[(size_t) i] = { (Module) i, k > 0.02f, k };
    }
    return r;
}
} // namespace cmp
