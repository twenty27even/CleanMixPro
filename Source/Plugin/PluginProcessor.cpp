#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace cmp;

static const char* const kModuleIds[kNumModules] = { "eq", "mud", "bass", "harsh", "dyn", "stereo" };
const char* const* CleanMixAudioProcessor::moduleIds() { return kModuleIds; }

juce::AudioProcessorValueTreeState::ParameterLayout CleanMixAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pid = [] (const String& s) { return ParameterID { s, 1 }; };
    // Clean value text for host + UI (no "70.0000000"): Hz and % without decimals, unitless with 2, others with 1.
    auto attrs = [] (const String& unit) {
        const int dp = (unit == "Hz" || unit == "%") ? 0 : (unit.isEmpty() ? 2 : 1);
        return AudioParameterFloatAttributes().withLabel (unit)
            .withStringFromValueFunction ([dp] (float v, int) { return String (v, dp); })
            .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); }); };

    layout.add (std::make_unique<AudioParameterBool> (pid ("active"), "Process On", true));
    layout.add (std::make_unique<AudioParameterChoice> (pid ("mode"), "Mode", StringArray { "Simple", "Pro" }, 0, AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (std::make_unique<AudioParameterChoice> (pid ("lang"), "Language", StringArray { "Russian", "English" }, 0, AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (std::make_unique<AudioParameterFloat> (pid ("strength"), "Strength", NormalisableRange<float> (0.f, 100.f), 75.f, attrs ("%")));
    layout.add (std::make_unique<AudioParameterChoice> (pid ("source"), "Source", StringArray { "Beat", "Vocal", "Full Mix", "Master" }, SrcFullMix));

    const char* names[kNumModules] = { "EQ Clean", "Mud Control", "Bass Control", "Harshness", "Dynamics", "Stereo" };
    SimpleMacros defaults;
    for (int i = 0; i < kNumModules; ++i)
    {
        layout.add (std::make_unique<AudioParameterBool> (pid (String ("s_") + kModuleIds[i] + "_on"), String (names[i]) + " On", true));
        layout.add (std::make_unique<AudioParameterFloat> (pid (String ("s_") + kModuleIds[i] + "_amt"), String (names[i]) + " Amount",
                                                           NormalisableRange<float> (0.f, 100.f), defaults.amt[i], attrs ("%")));
    }
    layout.add (std::make_unique<AudioParameterFloat> (pid ("out_gain"), "Output Gain", NormalisableRange<float> (-24.f, 12.f), 0.f, attrs ("dB")));
    layout.add (std::make_unique<AudioParameterBool> (pid ("auto_gain"), "Auto Gain", true));

    for (const auto& s : ProLayout::get().specs())
    {
        const String id (s.id), name (String (s.group) + " " + String (s.en));
        if (s.kind == PKind::Bool)        layout.add (std::make_unique<AudioParameterBool> (pid (id), name, s.def > 0.5f));
        else if (s.kind == PKind::Choice) { StringArray c; for (auto& x : s.choices) c.add (x); layout.add (std::make_unique<AudioParameterChoice> (pid (id), name, c, (int) s.def)); }
        else
        {
            NormalisableRange<float> r (s.min, s.max);
            if (s.centre > s.min && s.centre < s.max) r.setSkewForCentre (s.centre);
            layout.add (std::make_unique<AudioParameterFloat> (pid (id), name, r, s.def, attrs (String (s.unit))));
        }
    }
    return layout;
}

CleanMixAudioProcessor::CleanMixAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "STATE", createLayout())
{
    jassert (ProLayout::get().count() <= kMaxPro);
    active = apvts.getRawParameterValue ("active"); mode = apvts.getRawParameterValue ("mode"); lang = apvts.getRawParameterValue ("lang");
    strength = apvts.getRawParameterValue ("strength"); source = apvts.getRawParameterValue ("source");
    outGain = apvts.getRawParameterValue ("out_gain"); autoGain = apvts.getRawParameterValue ("auto_gain");
    for (int i = 0; i < kNumModules; ++i)
    {
        simpleOn[i]  = apvts.getRawParameterValue (juce::String ("s_") + kModuleIds[i] + "_on");
        simpleAmt[i] = apvts.getRawParameterValue (juce::String ("s_") + kModuleIds[i] + "_amt");
    }
    for (const auto& s : ProLayout::get().specs()) proRaw.push_back (apvts.getRawParameterValue (s.id));
}

bool CleanMixAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void CleanMixAudioProcessor::prepareToPlay (double sr, int)
{
    currentSampleRate = sr; engine.prepare (sr); needsSnap = true; lastSettings = readPro();
}

SimpleMacros CleanMixAudioProcessor::readMacros() const
{
    SimpleMacros m; m.strength = strength->load(); m.source = (int) source->load();
    for (int i = 0; i < kNumModules; ++i) { m.on[i] = simpleOn[i]->load() > 0.5f; m.amt[i] = simpleAmt[i]->load(); }
    return m;
}
ProSettings CleanMixAudioProcessor::readPro() const
{
    ProSettings p; for (size_t i = 0; i < proRaw.size(); ++i) p.v[i] = proRaw[i]->load();
    return mode->load() > 0.5f ? p : mapSimple (readMacros());
}

void CleanMixAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);

    const ProSettings ps = readPro();
    if (needsSnap || ! (ps == lastSettings)) { engine.setConfig (buildConfig (ps), needsSnap); lastSettings = ps; }
    engine.setGlobal (active->load() > 0.5f, autoGain->load() > 0.5f, outGain->load(), needsSnap);
    needsSnap = false;

    float mono[256]; float pkIn = 0.0f;
    auto feed = [&] (AnalyzerFifo& f, float& peak) {
        for (int pos = 0; pos < n; pos += 256)
        {
            const int m = std::min (256, n - pos);
            for (int i = 0; i < m; ++i) { mono[i] = 0.5f * (L[pos + i] + R[pos + i]); peak = std::max ({ peak, std::abs (L[pos + i]), std::abs (R[pos + i]) }); }
            f.push (mono, m);
        } };
    feed (preFifo, pkIn);

    engine.process (L, R, n);

    float pkOut = 0.0f; double sumSq = 0.0;
    for (int i = 0; i < n; ++i) { pkOut = std::max ({ pkOut, std::abs (L[i]), std::abs (R[i]) }); sumSq += (double) L[i] * L[i] + (double) R[i] * R[i]; }
    {
        float dummy = 0.0f; feed (postFifo, dummy);
    }
    const float decay = std::pow (0.5f, (float) n / (0.35f * (float) currentSampleRate.load()));
    inPeak.store (std::max (pkIn, inPeak.load() * decay)); outPeak.store (std::max (pkOut, outPeak.load() * decay));
    outRms.store (0.85f * outRms.load() + 0.15f * (float) std::sqrt (sumSq / (2.0 * n)));
    if (pkOut > 1.0f) clipCount.fetch_add (1);
}

void CleanMixAudioProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}

void CleanMixAudioProcessor::importSimpleToPro()
{
    const ProSettings ps = mapSimple (readMacros());
    const auto& specs = ProLayout::get().specs();
    for (size_t i = 0; i < specs.size(); ++i) setParam (specs[i].id, ps.v[i]);
}

void CleanMixAudioProcessor::applyPreset (int index)
{
    const auto& pr = presets(); if (index < 0 || index >= (int) pr.size()) return;
    const SimpleMacros& m = pr[(size_t) index].macros;
    setParam ("strength", m.strength); setParam ("source", (float) m.source);
    for (int i = 0; i < kNumModules; ++i) { setParam (juce::String ("s_") + kModuleIds[i] + "_on", m.on[i] ? 1.f : 0.f); setParam (juce::String ("s_") + kModuleIds[i] + "_amt", m.amt[i]); }
    const ProSettings ps = mapSimple (m);
    const auto& specs = ProLayout::get().specs();
    for (size_t i = 0; i < specs.size(); ++i) setParam (specs[i].id, ps.v[i]);
}

void CleanMixAudioProcessor::toggleAB()
{
    abState[ab] = apvts.copyState(); ab = 1 - ab;
    if (abState[ab].isValid()) apvts.replaceState (abState[ab].createCopy());
}

void CleanMixAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void CleanMixAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CleanMixAudioProcessor::createEditor() { return new CleanMixAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CleanMixAudioProcessor(); }
