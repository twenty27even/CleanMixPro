#pragma once
// CLEANMIX PRO processing chain (JUCE-free):
//   HPF/8-band EQ/LPF -> Mud (dyn EQ) -> Harsh (dyn EQ) -> 3-band compressor -> Mid/Side width
//   -> loudness-matching gain -> output gain -> click-free bypass
#include <vector>
#include "../DSP/ParametricEQ.h"
#include "../DSP/MultibandCompressor.h"
#include "../DSP/StereoProcessor.h"
#include "../DSP/AutoGain.h"
#include "../DSP/BypassFader.h"
#include "ProParams.h"

namespace cmp
{
struct EngineConfig
{
    ParametricEQParams eq; DynEqParams mud, harsh; MultibandParams mb; StereoParams st;
};

inline EngineConfig buildConfig (const ProSettings& s)
{
    const auto& L = ProLayout::get(); EngineConfig c;
    c.eq.hpf = { s[L.hpfOn] > 0.5f, s[L.hpfFreq], 12 * ((int) s[L.hpfSlope] + 1) };
    c.eq.lpf = { s[L.lpfOn] > 0.5f, s[L.lpfFreq], 12 * ((int) s[L.lpfSlope] + 1) };
    for (int i = 0; i < 8; ++i)
    {
        auto& b = c.eq.bands[(size_t) i];
        b.enabled = s[L.bandOn[i]] > 0.5f; b.freq = s[L.bandFreq[i]]; b.q = s[L.bandQ[i]]; b.gainDb = s[L.bandGain[i]];
        b.type = i == 0 ? FilterType::LowShelf : (i == 7 ? FilterType::HighShelf : FilterType::Peak);
    }
    auto dyn = [&] (const DynIdx& d) {
        DynEqParams p; p.enabled = s[d.on] > 0.5f; p.mode = DynMode::Cut; p.freq = s[d.freq]; p.q = s[d.q]; p.thresholdDb = s[d.thr];
        p.ratio = s[d.ratio]; p.attackMs = s[d.att]; p.releaseMs = s[d.rel]; p.rangeDb = s[d.range]; p.kneeDb = 6.0f; return p; };
    c.mud = dyn (L.mud); c.harsh = dyn (L.harsh);
    c.mb.xover1 = s[L.mbX1]; c.mb.xover2 = s[L.mbX2];
    for (int i = 0; i < 3; ++i)
    {
        auto& b = c.mb.bands[(size_t) i]; const auto& m = L.mb[i];
        b.enabled = s[m.on] > 0.5f; b.thresholdDb = s[m.thr]; b.ratio = s[m.ratio]; b.attackMs = s[m.att]; b.releaseMs = s[m.rel]; b.kneeDb = 6.0f; b.makeupDb = s[m.makeup];
    }
    c.st.width = s[L.stWidth] / 100.0f; c.st.midGainDb = s[L.stMid]; c.st.sideGainDb = s[L.stSide];
    c.st.bassMono = s[L.stBassOn] > 0.5f; c.st.bassMonoFreq = s[L.stBassFreq];
    return c;
}

class Engine
{
public:
    static constexpr int kMaxBlock = 2048;

    void prepare (double sampleRate)
    {
        fs = sampleRate; eq.prepare (fs); mud.prepare (fs); harsh.prepare (fs); mb.prepare (fs); st.prepare (fs);
        autoGain.prepare (fs); fader.prepare (fs); outGain.prepare (fs, 20.0);
        dryL.assign (kMaxBlock, 0.0f); dryR.assign (kMaxBlock, 0.0f);
        setConfig (EngineConfig{}, true); setGlobal (true, true, 0.0, true);
    }
    void reset() { eq.reset(); mud.reset(); harsh.reset(); mb.reset(); st.reset(); autoGain.reset(); }

    void setConfig (const EngineConfig& c, bool snap = false)
    {
        eq.setParams (c.eq, snap); mud.setParams (c.mud, snap); harsh.setParams (c.harsh, snap); mb.setParams (c.mb, snap); st.setParams (c.st, snap);
    }
    void setGlobal (bool active, bool autoGainOn, double outDb, bool snap = false)
    {
        fader.setBypassed (! active); autoGain.setEnabled (autoGainOn); outGain.setTarget (dbToLin (outDb));
        if (snap) { fader.snap (! active); outGain.snap (outGain.target()); }
    }

    void process (float* L, float* R, int n) noexcept
    {
        for (int pos = 0; pos < n; pos += kMaxBlock)
            processChunk (L + pos, R + pos, std::min (kMaxBlock, n - pos));
    }

    double mudCutDb() const noexcept   { return mud.dynamicGainDb(); }
    double harshCutDb() const noexcept { return harsh.dynamicGainDb(); }
    double bandGrDb (int i) const noexcept { return mb.grDb (i); }
    double autoGainDb() const noexcept { return autoGain.currentGainDb(); }

private:
    void processChunk (float* L, float* R, int n) noexcept
    {
        std::copy (L, L + n, dryL.begin()); std::copy (R, R + n, dryR.begin());
        eq.process (L, R, n); mud.process (L, R, n); harsh.process (L, R, n); mb.process (L, R, n); st.process (L, R, n);
        autoGain.process (dryL.data(), dryR.data(), L, R, n);
        for (int i = 0; i < n; ++i) { const double g = outGain.next(); L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g); }
        fader.process (dryL.data(), dryR.data(), L, R, n);
    }
    double fs = 48000;
    ParametricEQ eq; DynamicEqBand mud, harsh; MultibandCompressor mb; StereoProcessor st; AutoGain autoGain; BypassFader fader; Smoother outGain;
    std::vector<float> dryL, dryR;
};
} // namespace cmp
