#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "LookAndFeel.h"

using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

// ---------------------------------------------------------------------------------------------
// Real-time FFT spectrum analyser (Before = audio entering the plugin, After = audio leaving it).
class SpectrumView : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumView (CleanMixAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setRussian (bool ru);
    static constexpr int kOrder = 12, kN = 1 << kOrder;
private:
    void timerCallback() override;
    void updateSide (AnalyzerFifo&, std::array<float, kN>& hist, std::array<float, kN / 2>& db);
    juce::Path buildPath (const std::array<float, kN / 2>& db, juce::Rectangle<float> area) const;
    CleanMixAudioProcessor& proc;
    juce::dsp::FFT fft { kOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) kN, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, kN> histPre {}, histPost {};
    std::array<float, kN * 2> work {};
    std::array<float, kN / 2> dbPre {}, dbPost {};
    juce::TextButton beforeBtn, afterBtn;
    bool ru = true;
};

// Live level meters + numeric readouts (peak / RMS / clip) from the real signal.
class MeterStrip : public juce::Component, private juce::Timer
{
public:
    explicit MeterStrip (CleanMixAudioProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    CleanMixAudioProcessor& proc; float inDb = -90, outDb = -90, holdDb = -90, rmsDb = -90; int lastClip = 0; double clipUntil = 0;
};

class PowerButton : public juce::ToggleButton
{
public:
    void paintButton (juce::Graphics&, bool, bool) override;
    juce::String top, sub;
};

// One SIMPLE-mode module: switch, description, amount knob.
class ModuleCard : public juce::Component
{
public:
    ModuleCard (CleanMixAudioProcessor&, int moduleIndex);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setTexts (const juce::String& title, const juce::String& desc, const juce::String& onLabel);
private:
    juce::ToggleButton on; juce::Slider knob; juce::String title, desc;
    std::unique_ptr<ButtonAtt> onAtt; std::unique_ptr<SliderAtt> knobAtt;
};

// Scrollable page of PRO controls generated from the shared parameter table.
class ProPage : public juce::Component
{
public:
    struct Row { juce::String en, ru; std::vector<int> specs; int perLine; };
    ProPage (CleanMixAudioProcessor&, std::vector<Row>);
    void setRussian (bool ru);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Cell { int spec; std::unique_ptr<juce::Component> comp; juce::Label label; std::unique_ptr<SliderAtt> sAtt; std::unique_ptr<ButtonAtt> bAtt; std::unique_ptr<ComboAtt> cAtt; };
    CleanMixAudioProcessor& proc; std::vector<Row> rows; std::vector<std::vector<std::unique_ptr<Cell>>> cells; bool ru = true;
    static constexpr int kLineH = 34, kRowPad = 10, kTitleW = 120;
public:
    int preferredHeight() const;
};

class CleanMixAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CleanMixAudioProcessorEditor (CleanMixAudioProcessor&);
    ~CleanMixAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showProPage (int i);   // public so the self-test can screenshot every page
private:
    void timerCallback() override;
    void refreshTexts();
    juce::String tr (const char* en, const char* ru) const { return juce::String::fromUTF8 (isRu ? ru : en); }

    CleanMixAudioProcessor& proc; ui::CmpLookAndFeel laf;
    bool isRu = true, isPro = false; int proPageIdx = 0;

    // header
    juce::TextButton simpleBtn, proBtn, abBtn, undoBtn, redoBtn, langBtn, importBtn; juce::ComboBox presetBox;
    std::unique_ptr<juce::ParameterAttachment> modeAtt;
    // simple panel
    PowerButton power; std::unique_ptr<ButtonAtt> powerAtt;
    juce::Slider strength; std::unique_ptr<SliderAtt> strengthAtt; juce::Label strengthLbl, sourceLbl;
    std::array<juce::TextButton, 4> sourceBtn; std::unique_ptr<juce::ParameterAttachment> sourceAtt;
    std::array<std::unique_ptr<ModuleCard>, cmp::kNumModules> cards;
    juce::String summaryText, panelTitle, panelSub;
    // pro
    std::array<juce::TextButton, 4> proTabs; std::vector<std::unique_ptr<ProPage>> pages; std::vector<std::unique_ptr<juce::Viewport>> viewports;
    // shared
    SpectrumView spectrum; MeterStrip meters;
    juce::Slider outGain; std::unique_ptr<SliderAtt> outAtt; juce::ToggleButton autoGain; std::unique_ptr<ButtonAtt> autoAtt; juce::Label outLbl;
    juce::Rectangle<int> simpleArea, cardsArea, proArea, specArea, bottomArea, headerArea;
    int lastSummaryHash = 0; bool ready = false;   // resized() must not run before all children exist
};
