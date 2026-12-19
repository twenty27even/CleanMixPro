#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Engine/Engine.h"
#include "../Engine/SimpleMapping.h"
#include "../Engine/Presets.h"

// Single-producer / single-consumer sample FIFO feeding the spectrum analyser with REAL audio.
struct AnalyzerFifo
{
    static constexpr int kSize = 16384;
    void push (const float* x, int n) noexcept
    {
        int s1, n1, s2, n2; fifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) std::copy (x, x + n1, data.begin() + s1);
        if (n2 > 0) std::copy (x + n1, x + n1 + n2, data.begin() + s2);
        fifo.finishedWrite (n1 + n2);
    }
    int pull (float* dst, int maxN) noexcept
    {
        int s1, n1, s2, n2; fifo.prepareToRead (maxN, s1, n1, s2, n2);
        if (n1 > 0) std::copy (data.begin() + s1, data.begin() + s1 + n1, dst);
        if (n2 > 0) std::copy (data.begin() + s2, data.begin() + s2 + n2, dst + n1);
        fifo.finishedRead (n1 + n2); return n1 + n2;
    }
    juce::AbstractFifo fifo { kSize };
    std::array<float, kSize> data {};
};

class CleanMixAudioProcessor : public juce::AudioProcessor
{
public:
    CleanMixAudioProcessor();
    ~CleanMixAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "CLEANMIX PRO"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- UI-facing helpers (message thread) ----
    cmp::SimpleMacros readMacros() const;
    cmp::ProSettings  readPro() const;
    void setParam (const juce::String& id, float realValue);
    void applyPreset (int index);          // sets SIMPLE macros and seeds PRO from them
    void importSimpleToPro();
    void toggleAB();
    int  currentAB() const { return ab; }
    bool isRussian() const { return lang->load() < 0.5f; }
    bool isProMode() const { return mode->load() > 0.5f; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const char* const* moduleIds();   // "eq","mud","bass","harsh","dyn","stereo"

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    // ---- real measurements for the UI ----
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, outRms { 0 };
    std::atomic<int>   clipCount { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    AnalyzerFifo preFifo, postFifo;
    cmp::Engine engine;

private:
    std::atomic<float>* active = nullptr; std::atomic<float>* mode = nullptr; std::atomic<float>* lang = nullptr;
    std::atomic<float>* strength = nullptr; std::atomic<float>* source = nullptr;
    std::atomic<float>* simpleOn[cmp::kNumModules] {}; std::atomic<float>* simpleAmt[cmp::kNumModules] {};
    std::atomic<float>* outGain = nullptr; std::atomic<float>* autoGain = nullptr;
    std::vector<std::atomic<float>*> proRaw;
    cmp::ProSettings lastSettings; bool needsSnap = true;
    juce::ValueTree abState[2]; int ab = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanMixAudioProcessor)
};
