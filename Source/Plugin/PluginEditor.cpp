#include "PluginEditor.h"
#include "../Engine/SimpleMapping.h"

using namespace ui;
using juce::String;

// =============================================================================================
//  SpectrumView
// =============================================================================================
SpectrumView::SpectrumView (CleanMixAudioProcessor& p) : proc (p)
{
    for (auto* b : { &beforeBtn, &afterBtn }) { b->setClickingTogglesState (true); b->setToggleState (true, juce::dontSendNotification); addAndMakeVisible (b); b->onClick = [this] { repaint(); }; }
    dbPre.fill (-120.0f); dbPost.fill (-120.0f);
    startTimerHz (30);
}
void SpectrumView::setRussian (bool r) { ru = r; beforeBtn.setButtonText (String::fromUTF8 (r ? "До" : "Before")); afterBtn.setButtonText (String::fromUTF8 (r ? "После" : "After")); repaint(); }
void SpectrumView::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    afterBtn.setBounds (r.removeFromTop (26).removeFromRight (80)); r = getLocalBounds().reduced (12, 8);
    beforeBtn.setBounds (r.removeFromTop (26).removeFromRight (170).removeFromLeft (80));
}
void SpectrumView::updateSide (AnalyzerFifo& f, std::array<float, kN>& hist, std::array<float, kN / 2>& db)
{
    float tmp[2048]; int got;
    while ((got = f.pull (tmp, 2048)) > 0)
    {
        if (got >= kN) std::copy (tmp + got - kN, tmp + got, hist.begin());
        else { std::memmove (hist.data(), hist.data() + got, (size_t) (kN - got) * sizeof (float)); std::copy (tmp, tmp + got, hist.begin() + (kN - got)); }
    }
    std::copy (hist.begin(), hist.end(), work.begin()); std::fill (work.begin() + kN, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) kN);
    fft.performFrequencyOnlyForwardTransform (work.data());
    for (int k = 0; k < kN / 2; ++k)
    {
        const float d = 20.0f * std::log10 (std::max (work[(size_t) k] / ((float) kN * 0.25f), 1.0e-6f));   // dBFS of a sine's peak
        db[(size_t) k] = d > db[(size_t) k] ? d : std::max (d, db[(size_t) k] - 1.4f);
    }
}
void SpectrumView::timerCallback() { updateSide (proc.preFifo, histPre, dbPre); updateSide (proc.postFifo, histPost, dbPost); repaint(); }

juce::Path SpectrumView::buildPath (const std::array<float, kN / 2>& db, juce::Rectangle<float> a) const
{
    const double fs = proc.currentSampleRate.load(); juce::Path p; const int w = (int) a.getWidth();
    auto yOf = [&] (float d) { return a.getY() + a.getHeight() * juce::jlimit (0.0f, 1.0f, -d / 80.0f); };
    for (int px = 0; px <= w; ++px)
    {
        const double f0 = 20.0 * std::pow (1000.0, (double) px / w), f1 = 20.0 * std::pow (1000.0, (double) (px + 1) / w);
        const double k0 = f0 * kN / fs, k1 = f1 * kN / fs; float d;
        if (k1 - k0 < 1.0) { const int i = juce::jlimit (0, kN / 2 - 2, (int) k0); const float t = (float) (0.5 * (k0 + k1) - i); d = db[(size_t) i] * (1 - t) + db[(size_t) i + 1] * t; }
        else { d = -120.0f; for (int k = (int) k0; k <= std::min ((int) k1, kN / 2 - 1); ++k) d = std::max (d, db[(size_t) k]); }
        const float x = a.getX() + (float) px, y = yOf (d);
        if (px == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    return p;
}
void SpectrumView::paint (juce::Graphics& g)
{
    g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 14.0f);
    g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 14.0f, 1.0f);
    g.setColour (text); g.setFont (font (13.5f, true)); g.drawText (String::fromUTF8 (ru ? "АНАЛИЗ МИКСА" : "MIX ANALYSIS"), 16, 10, 220, 22, juce::Justification::centredLeft);
    auto a = getLocalBounds().toFloat().withTrimmedTop (40).withTrimmedBottom (26).withTrimmedLeft (14).withTrimmedRight (46);
    g.setColour (bg.withAlpha (0.7f)); g.fillRoundedRectangle (a, 6.0f);
    g.setFont (font (11.0f)); const double lf = std::log10 (1000.0);
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
    {
        const float x = a.getX() + a.getWidth() * (float) (std::log10 (f / 20.0) / lf);
        g.setColour (line.withAlpha (0.8f)); g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
        g.setColour (dim); g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "kHz" : String ((int) f) + "Hz", (int) x - 24, (int) a.getBottom() + 4, 48, 14, juce::Justification::centred);
    }
    for (int d : { 0, -20, -40, -60 })
    {
        const float y = a.getY() + a.getHeight() * (float) (-d) / 80.0f;
        g.setColour (line.withAlpha (0.8f)); g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
        g.setColour (dim); g.drawText (String (d) + " dB", (int) a.getRight() + 4, (int) y - 7, 44, 14, juce::Justification::centredLeft);
    }
    juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (a.toNearestInt());
    if (beforeBtn.getToggleState())
    { g.setColour (juce::Colours::white.withAlpha (0.55f)); g.strokePath (buildPath (dbPre, a), juce::PathStrokeType (1.4f)); }
    if (afterBtn.getToggleState())
    {
        auto line1 = buildPath (dbPost, a); auto fill = line1; fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.55f), 0, a.getY(), accent.withAlpha (0.02f), 0, a.getBottom(), false)); g.fillPath (fill);
        g.setColour (accentHi); g.strokePath (line1, juce::PathStrokeType (1.8f));
    }
}

// =============================================================================================
//  MeterStrip
// =============================================================================================
MeterStrip::MeterStrip (CleanMixAudioProcessor& p) : proc (p) { startTimerHz (30); }
void MeterStrip::timerCallback()
{
    auto db = [] (float v) { return 20.0f * std::log10 (std::max (v, 1.0e-5f)); };
    inDb = db (proc.inPeak.load()); outDb = db (proc.outPeak.load()); holdDb = std::max (outDb, holdDb - 0.5f); rmsDb = db (proc.outRms.load());
    const int c = proc.clipCount.load(); if (c != lastClip) { lastClip = c; clipUntil = juce::Time::getMillisecondCounterHiRes() + 1500.0; }
    repaint();
}
void MeterStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat(); const bool clip = juce::Time::getMillisecondCounterHiRes() < clipUntil;
    auto bar = [&] (juce::Rectangle<float> b, float d, const String& name) {
        g.setColour (dim); g.setFont (font (11.0f)); g.drawText (name, b.removeFromLeft (26), juce::Justification::centredLeft);
        g.setColour (line); g.fillRoundedRectangle (b, 3.0f);
        const float t = juce::jlimit (0.0f, 1.0f, (d + 60.0f) / 60.0f);
        g.setGradientFill (juce::ColourGradient (accentLo, b.getX(), 0, d > -1.0f ? warn : accentHi, b.getRight(), 0, false));
        g.fillRoundedRectangle (b.withWidth (b.getWidth() * t), 3.0f); };
    auto top = r.removeFromTop (r.getHeight() * 0.5f).reduced (0, 3), bot = r.reduced (0, 3);
    bar (top.removeFromLeft (150), inDb, "IN"); bar (bot.removeFromLeft (150), outDb, "OUT");
    g.setFont (font (12.5f)); g.setColour (dim);
    auto t = getLocalBounds().toFloat().withTrimmedLeft (168);
    g.drawText ("Peak " + String (holdDb, 1) + " dB", t.removeFromLeft (110), juce::Justification::centredLeft);
    g.drawText ("RMS " + String (rmsDb, 1) + " dB", t.removeFromLeft (110), juce::Justification::centredLeft);
    g.setColour (clip ? warn : line); g.fillRoundedRectangle (t.removeFromLeft (46).reduced (0, 8), 4.0f);
    g.setColour (clip ? juce::Colours::white : dim); g.drawText ("CLIP", getLocalBounds().toFloat().withTrimmedLeft (168 + 220).withWidth (46), juce::Justification::centred);
}

// =============================================================================================
//  PowerButton, ModuleCard
// =============================================================================================
void PowerButton::paintButton (juce::Graphics& g, bool hl, bool)
{
    auto r = getLocalBounds().toFloat().reduced (6.0f); const float d = std::min (r.getWidth(), r.getHeight()); r = r.withSizeKeepingCentre (d, d);
    const bool on = getToggleState();
    if (on) { for (int i = 5; i > 0; --i) { g.setColour (accent.withAlpha (0.035f * (float) (6 - i))); g.fillEllipse (r.expanded ((float) i * 4.0f)); } }
    g.setGradientFill (juce::ColourGradient (panel2.brighter (0.1f), r.getX(), r.getY(), bg, r.getRight(), r.getBottom(), false)); g.fillEllipse (r);
    juce::Path ring; ring.addCentredArc (r.getCentreX(), r.getCentreY(), d * 0.5f - 3, d * 0.5f - 3, 0, 0.0f, juce::MathConstants<float>::twoPi, true);
    g.setGradientFill (juce::ColourGradient (on ? accentHi : line, r.getX(), r.getY(), on ? accentLo : line, r.getRight(), r.getBottom(), false));
    g.strokePath (ring, juce::PathStrokeType (on ? 6.0f : 3.0f)); if (hl) { g.setColour (accent.withAlpha (0.12f)); g.fillEllipse (r.reduced (8)); }
    const float cx = r.getCentreX(), cy = r.getCentreY() - d * 0.12f, ir = d * 0.11f;
    juce::Path p; p.addCentredArc (cx, cy, ir, ir, 0, 0.55f, juce::MathConstants<float>::twoPi - 0.55f, true); p.startNewSubPath (cx, cy - ir * 1.35f); p.lineTo (cx, cy);
    g.setColour (on ? ui::text : dim); g.strokePath (p, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont (font (d * 0.14f, true)); g.drawText (top, (int) r.getX(), (int) (cy + ir * 1.7f), (int) d, (int) (d * 0.18f), juce::Justification::centred);
    g.setColour (dim); g.setFont (font (d * 0.065f)); g.drawText (sub, (int) r.getX(), (int) (cy + ir * 1.7f + d * 0.17f), (int) d, (int) (d * 0.1f), juce::Justification::centred);
}

ModuleCard::ModuleCard (CleanMixAudioProcessor& p, int m)
{
    const String id = String ("s_") + CleanMixAudioProcessor::moduleIds()[m];
    addAndMakeVisible (on); addAndMakeVisible (knob);
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); knob.setTextValueSuffix (" %"); knob.setNumDecimalPlacesToDisplay (0);
    knob.setColour (juce::Slider::textBoxTextColourId, text);
    onAtt = std::make_unique<ButtonAtt> (p.apvts, id + "_on", on); knobAtt = std::make_unique<SliderAtt> (p.apvts, id + "_amt", knob);
}
void ModuleCard::setTexts (const String& t, const String& d, const String&) { title = t; desc = d; repaint(); }
void ModuleCard::resized() { auto r = getLocalBounds().reduced (10, 8); on.setBounds (r.removeFromTop (22).removeFromLeft (44)); knob.setBounds (r.removeFromBottom (std::max (60, getHeight() - 104))); }
void ModuleCard::paint (juce::Graphics& g)
{
    g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.5f), 12.0f, 1.0f);
    g.setColour (text); g.setFont (font (12.5f, true)); g.drawText (title, 14, 36, getWidth() - 24, 18, juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (11.0f)); g.drawFittedText (desc, 14, 55, getWidth() - 26, 34, juce::Justification::topLeft, 2, 0.9f);
}

// =============================================================================================
//  ProPage
// =============================================================================================
ProPage::ProPage (CleanMixAudioProcessor& p, std::vector<Row> r) : proc (p), rows (std::move (r))
{
    const auto& specs = cmp::ProLayout::get().specs();
    for (auto& row : rows)
    {
        cells.emplace_back();
        for (int si : row.specs)
        {
            const auto& s = specs[(size_t) si]; auto c = std::make_unique<Cell>(); c->spec = si;
            if (s.kind == cmp::PKind::Float)
            {
                auto sl = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20); sl->setTextValueSuffix (s.unit.empty() ? "" : " " + String (s.unit));
                sl->setNumDecimalPlacesToDisplay (s.unit == "Hz" ? 0 : (s.unit == "" ? 2 : 1)); sl->setColour (juce::Slider::textBoxTextColourId, text);
                c->sAtt = std::make_unique<SliderAtt> (p.apvts, s.id, *sl); c->comp = std::move (sl);
            }
            else if (s.kind == cmp::PKind::Bool)
            { auto b = std::make_unique<juce::ToggleButton>(); c->bAtt = std::make_unique<ButtonAtt> (p.apvts, s.id, *b); c->comp = std::move (b); }
            else
            { auto cb = std::make_unique<juce::ComboBox>(); for (int i = 0; i < (int) s.choices.size(); ++i) cb->addItem (s.choices[(size_t) i], i + 1);
              c->cAtt = std::make_unique<ComboAtt> (p.apvts, s.id, *cb); c->comp = std::move (cb); }
            addAndMakeVisible (*c->comp);
            if (s.kind != cmp::PKind::Bool) { c->label.setFont (font (11.5f)); c->label.setColour (juce::Label::textColourId, dim); addAndMakeVisible (c->label); }
            cells.back().push_back (std::move (c));
        }
    }
    setRussian (true);
}
void ProPage::setRussian (bool r)
{
    ru = r; const auto& specs = cmp::ProLayout::get().specs();
    for (auto& row : cells) for (auto& c : row)
    {
        const auto& s = specs[(size_t) c->spec]; const String name = String::fromUTF8 ((r ? s.ru : s.en).c_str());
        if (s.kind == cmp::PKind::Bool) static_cast<juce::ToggleButton*> (c->comp.get())->setButtonText (name); else c->label.setText (name, juce::dontSendNotification);
    }
    repaint();
}
int ProPage::preferredHeight() const
{
    int h = 8; for (auto& r : rows) h += (((int) r.specs.size() + r.perLine - 1) / r.perLine) * kLineH + kRowPad; return h + 8;
}
void ProPage::resized()
{
    int y = 8;
    for (size_t ri = 0; ri < rows.size(); ++ri)
    {
        const int per = rows[ri].perLine, lines = ((int) rows[ri].specs.size() + per - 1) / per, cw = (getWidth() - kTitleW - 20) / per;
        for (size_t ci = 0; ci < cells[ri].size(); ++ci)
        {
            auto& c = *cells[ri][ci]; const int line = (int) ci / per, col = (int) ci % per;
            juce::Rectangle<int> b (kTitleW + col * cw, y + line * kLineH, cw - 12, kLineH - 4);
            if (dynamic_cast<juce::ToggleButton*> (c.comp.get())) c.comp->setBounds (b);
            else { c.label.setBounds (b.removeFromLeft (70)); c.comp->setBounds (b); }
        }
        y += lines * kLineH + kRowPad;
    }
}
void ProPage::paint (juce::Graphics& g)
{
    int y = 8;
    for (auto& r : rows)
    {
        const int lines = ((int) r.specs.size() + r.perLine - 1) / r.perLine;
        g.setColour (panel); g.fillRoundedRectangle (6.0f, (float) y - 3, (float) getWidth() - 12, (float) (lines * kLineH + 2), 8.0f);
        g.setColour (accentHi); g.setFont (font (13.0f, true)); g.drawText (ru ? r.ru : r.en, 16, y, kTitleW - 8, kLineH, juce::Justification::centredLeft);
        y += lines * kLineH + kRowPad;
    }
}

// =============================================================================================
//  Editor
// =============================================================================================
static const char* kModEn[6]   = { "EQ CLEAN", "MUD CONTROL", "BASS CONTROL", "HARSHNESS", "DYNAMICS", "STEREO" };
static const char* kModDescEn[6] = { "Removes frequency conflicts", "Reduces muddiness", "Keeps the lows under control", "Softens harshness", "Evens out loudness", "Gentle, mono-safe widening" };
static const char* kModDescRu[6] = { "Убирает конфликт частот", "Убирает мутность", "Контроль низких частот", "Смягчает резкость", "Выравнивает громкость", "Мягкое стерео, безопасное в моно" };
static const char* kSrcEn[4] = { "Beat", "Vocal", "Full mix", "Master" };
static const char* kSrcRu[4] = { "Бит", "Вокал", "Полный микс", "Мастер" };

CleanMixAudioProcessorEditor::CleanMixAudioProcessorEditor (CleanMixAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), spectrum (p), meters (p)
{
    setLookAndFeel (&laf); setResizable (true, true); setResizeLimits (960, 600, 1500, 1000); setSize (1100, 700);
    for (auto* c : std::initializer_list<juce::Component*> { &simpleBtn, &proBtn, &abBtn, &undoBtn, &redoBtn, &langBtn, &importBtn, &presetBox, &power, &strength, &strengthLbl, &sourceLbl,
                                                              &spectrum, &meters, &outGain, &autoGain, &outLbl }) addAndMakeVisible (c);

    // mode switch
    for (auto* b : { &simpleBtn, &proBtn }) { b->setClickingTogglesState (false); }
    simpleBtn.onClick = [this] { modeAtt->setValueAsCompleteGesture (0.0f); }; proBtn.onClick = [this] { modeAtt->setValueAsCompleteGesture (1.0f); };
    modeAtt = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("mode"), [this] (float v) { isPro = v > 0.5f; simpleBtn.setToggleState (! isPro, juce::dontSendNotification); proBtn.setToggleState (isPro, juce::dontSendNotification); resized(); repaint(); });
    modeAtt->sendInitialUpdate();

    langBtn.onClick = [this] { proc.setParam ("lang", proc.isRussian() ? 1.0f : 0.0f); };
    abBtn.onClick = [this] { proc.toggleAB(); abBtn.setButtonText (proc.currentAB() == 0 ? "A" : "B"); }; abBtn.setButtonText ("A");
    undoBtn.setButtonText (String::fromUTF8 ("\xE2\x86\xB6")); redoBtn.setButtonText (String::fromUTF8 ("\xE2\x86\xB7"));
    undoBtn.onClick = [this] { proc.undoManager.undo(); }; redoBtn.onClick = [this] { proc.undoManager.redo(); };
    importBtn.onClick = [this] { proc.importSimpleToPro(); };

    for (size_t i = 0; i < cmp::presets().size(); ++i) presetBox.addItem (String::fromUTF8 (cmp::presets()[i].en), (int) i + 1);
    presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.applyPreset (presetBox.getSelectedId() - 1); };

    powerAtt = std::make_unique<ButtonAtt> (proc.apvts, "active", power);
    strength.setSliderStyle (juce::Slider::LinearHorizontal); strength.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20); strength.setTextValueSuffix (" %"); strength.setNumDecimalPlacesToDisplay (0);
    strengthAtt = std::make_unique<SliderAtt> (proc.apvts, "strength", strength);
    for (int i = 0; i < 4; ++i) { addAndMakeVisible (sourceBtn[(size_t) i]); sourceBtn[(size_t) i].onClick = [this, i] { sourceAtt->setValueAsCompleteGesture ((float) i); }; }
    sourceAtt = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("source"), [this] (float v) { for (int i = 0; i < 4; ++i) sourceBtn[(size_t) i].setToggleState ((int) v == i, juce::dontSendNotification); });
    sourceAtt->sendInitialUpdate();
    for (int i = 0; i < cmp::kNumModules; ++i) { cards[(size_t) i] = std::make_unique<ModuleCard> (proc, i); addAndMakeVisible (*cards[(size_t) i]); }

    // PRO pages ---------------------------------------------------------------------------------
    const auto& L = cmp::ProLayout::get();
    using Row = ProPage::Row;
    auto band = [&] (int i) { return Row { "Band " + String (i + 1), String::fromUTF8 (("Полоса " + std::to_string (i + 1)).c_str()), { L.bandOn[i], L.bandFreq[i], L.bandQ[i], L.bandGain[i] }, 4 }; };
    std::vector<Row> eqRows { { "High-pass", String::fromUTF8 ("ФВЧ"), { L.hpfOn, L.hpfFreq, L.hpfSlope }, 3 }, { "Low-pass", String::fromUTF8 ("ФНЧ"), { L.lpfOn, L.lpfFreq, L.lpfSlope }, 3 } };
    for (int i = 0; i < 8; ++i) eqRows.push_back (band (i));
    auto dynRow = [&] (const cmp::DynIdx& d, const char* en, const char* ru) { return Row { en, String::fromUTF8 (ru), { d.on, d.freq, d.q, d.thr, d.ratio, d.att, d.rel, d.range }, 4 }; };
    std::vector<Row> dynRows { dynRow (L.mud, "Mud (dynamic EQ)", "Мутность (дин. EQ)"), dynRow (L.harsh, "Harsh (dynamic EQ)", "Резкость (дин. EQ)") };
    std::vector<Row> mbRows { { "Crossovers", String::fromUTF8 ("Кроссоверы"), { L.mbX1, L.mbX2 }, 2 } };
    const char* mbEn[3] = { "Low band", "Mid band", "High band" }; const char* mbRu[3] = { "Нижняя полоса", "Средняя полоса", "Верхняя полоса" };
    for (int i = 0; i < 3; ++i) mbRows.push_back ({ mbEn[i], String::fromUTF8 (mbRu[i]), { L.mb[i].on, L.mb[i].thr, L.mb[i].ratio, L.mb[i].att, L.mb[i].rel, L.mb[i].makeup }, 3 });
    std::vector<Row> stRows { { "Stereo / Mid-Side", String::fromUTF8 ("Стерео / Mid-Side"), { L.stWidth, L.stMid, L.stSide, L.stBassOn, L.stBassFreq }, 3 } };
    for (auto& rows : { eqRows, dynRows, mbRows, stRows })
    {
        pages.push_back (std::make_unique<ProPage> (proc, rows)); viewports.push_back (std::make_unique<juce::Viewport>());
        viewports.back()->setViewedComponent (pages.back().get(), false); viewports.back()->setScrollBarsShown (true, false); addChildComponent (*viewports.back());
    }
    for (int i = 0; i < 4; ++i) { addAndMakeVisible (proTabs[(size_t) i]); proTabs[(size_t) i].onClick = [this, i] { showProPage (i); }; }

    outGain.setSliderStyle (juce::Slider::LinearHorizontal); outGain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20); outGain.setTextValueSuffix (" dB"); outGain.setNumDecimalPlacesToDisplay (1);
    outAtt = std::make_unique<SliderAtt> (proc.apvts, "out_gain", outGain); autoAtt = std::make_unique<ButtonAtt> (proc.apvts, "auto_gain", autoGain);
    isRu = ! proc.isRussian(); showProPage (0); refreshTexts(); ready = true; resized(); startTimerHz (10);
}
CleanMixAudioProcessorEditor::~CleanMixAudioProcessorEditor() { setLookAndFeel (nullptr); }

void CleanMixAudioProcessorEditor::showProPage (int i)
{
    proPageIdx = i; for (size_t k = 0; k < proTabs.size(); ++k) proTabs[k].setToggleState ((int) k == i, juce::dontSendNotification);
    for (size_t k = 0; k < viewports.size(); ++k) viewports[k]->setVisible (isPro && (int) k == i);
}
void CleanMixAudioProcessorEditor::refreshTexts()
{
    isRu = proc.isRussian();
    simpleBtn.setButtonText ("SIMPLE"); proBtn.setButtonText ("PRO"); langBtn.setButtonText (isRu ? "RU" : "EN"); importBtn.setButtonText (tr ("Import from SIMPLE", "Взять из SIMPLE"));
    presetBox.setTextWhenNothingSelected (tr ("Preset…", "Пресет…"));
    power.top = "CLEAN"; power.sub = tr ("Improve the mix", "Улучшить микс"); power.repaint();
    strengthLbl.setText (tr ("Processing strength", "Сила обработки"), juce::dontSendNotification); sourceLbl.setText (tr ("Source", "Источник"), juce::dontSendNotification);
    for (int i = 0; i < 4; ++i) sourceBtn[(size_t) i].setButtonText (String::fromUTF8 (isRu ? kSrcRu[i] : kSrcEn[i]));
    for (int i = 0; i < cmp::kNumModules; ++i) cards[(size_t) i]->setTexts (kModEn[i], String::fromUTF8 (isRu ? kModDescRu[i] : kModDescEn[i]), "");
    const char* tabEn[4] = { "EQ", "DYNAMIC EQ", "MULTIBAND", "STEREO" }; const char* tabRu[4] = { "EQ", "ДИНАМ. EQ", "МУЛЬТИБАНД", "СТЕРЕО" };
    for (int i = 0; i < 4; ++i) proTabs[(size_t) i].setButtonText (String::fromUTF8 (isRu ? tabRu[i] : tabEn[i]));
    outLbl.setText (tr ("OUTPUT", "ВЫХОД"), juce::dontSendNotification); autoGain.setButtonText (tr ("Auto gain", "Авто-громкость"));
    for (auto& pg : pages) pg->setRussian (isRu);
    spectrum.setRussian (isRu); panelTitle = tr ("QUICK CLEAN", "БЫСТРАЯ ОЧИСТКА"); panelSub = tr ("Remove the mud and make the mix cleaner", "Убрать кашу и сделать микс чище");
    lastSummaryHash = 0; repaint();
}
void CleanMixAudioProcessorEditor::timerCallback()
{
    if (proc.isRussian() != isRu) refreshTexts();
    abBtn.setButtonText (proc.currentAB() == 0 ? "A" : "B");
    // summary: derived from the SAME mapping the audio engine uses
    const auto m = proc.readMacros(); const auto ps = cmp::mapSimple (m); const auto& L = cmp::ProLayout::get(); const auto sum = cmp::summarise (m);
    String t; auto line = [&] (const String& s) { t << juce::String::fromUTF8 ("\xE2\x9C\x93  ") << s << "\n"; };
    if (sum[0].active) line (tr ("Subsonic cut ", "Убраны инфразвуки: ФВЧ ") + String ((int) ps[L.hpfFreq]) + " Hz");
    if (sum[1].active) line (tr ("Mud controlled (", "Убрана мутность (") + String ((int) ps[L.mud.freq]) + tr (" Hz, up to -", " Гц, до -") + String (ps[L.mud.range], 1) + " dB)");
    if (sum[2].active) line (tr ("Lows balanced (below ", "Сбалансированы низкие (до ") + String ((int) ps[L.mbX1]) + tr (" Hz)", " Гц)"));
    if (sum[3].active) line (tr ("Harshness softened (", "Смягчена резкость (") + String (ps[L.harsh.freq] / 1000.0f, 1) + tr (" kHz, up to -", " кГц, до -") + String (ps[L.harsh.range], 1) + " dB)");
    if (sum[4].active) line (tr ("Dynamics levelled", "Выровнена динамика"));
    if (sum[5].active) line (tr ("Stereo ", "Стерео ") + String ((int) ps[L.stWidth]) + tr ("% (mono-safe)", "% (безопасно в моно)"));
    if (t.isEmpty()) t = tr ("No processing active", "Обработка не активна");
    if (t.hashCode() != lastSummaryHash) { lastSummaryHash = t.hashCode(); summaryText = t; repaint (simpleArea); }
}

void CleanMixAudioProcessorEditor::resized()
{
    if (! ready) return;
    auto r = getLocalBounds(); headerArea = r.removeFromTop (64); bottomArea = r.removeFromBottom (58); r = r.reduced (14, 8);
    auto h = headerArea.reduced (16, 14); h.removeFromLeft (290);
    simpleBtn.setBounds (h.removeFromLeft (120)); h.removeFromLeft (8); proBtn.setBounds (h.removeFromLeft (120)); h.removeFromLeft (20);
    presetBox.setBounds (h.removeFromLeft (220)); h.removeFromLeft (10); abBtn.setBounds (h.removeFromLeft (44)); h.removeFromLeft (6); undoBtn.setBounds (h.removeFromLeft (38)); h.removeFromLeft (4); redoBtn.setBounds (h.removeFromLeft (38));
    langBtn.setBounds (h.removeFromRight (52));
    importBtn.setVisible (isPro);

    auto b = bottomArea.reduced (20, 10); outLbl.setBounds (b.removeFromLeft (70)); outGain.setBounds (b.removeFromLeft (300)); b.removeFromLeft (10); autoGain.setBounds (b.removeFromLeft (150)); meters.setBounds (b.removeFromRight (460));

    const bool simple = ! isPro;
    for (auto* c : std::initializer_list<juce::Component*> { &power, &strength, &strengthLbl, &sourceLbl }) c->setVisible (simple);
    for (auto& s : sourceBtn) s.setVisible (simple); for (auto& c : cards) c->setVisible (simple); for (auto& t : proTabs) t.setVisible (! simple);
    if (simple)
    {
        auto left = r.removeFromLeft (310); simpleArea = left; r.removeFromLeft (12);
        auto l = left.reduced (16, 14); l.removeFromTop (46);
        power.setBounds (l.removeFromTop (std::min (220, l.getHeight() / 2)).withSizeKeepingCentre (220, std::min (220, l.getHeight() / 2)));
        strengthLbl.setBounds (l.removeFromTop (22)); strength.setBounds (l.removeFromTop (28)); l.removeFromTop (8);
        auto src = l.removeFromTop (36); const int sw = src.getWidth() / 4; for (int i = 0; i < 4; ++i) sourceBtn[(size_t) i].setBounds (src.removeFromLeft (sw).reduced (2, 0));
        sourceLbl.setBounds (0, 0, 0, 0); l.removeFromTop (10);
        specArea = r.removeFromTop ((int) (r.getHeight() * 0.50f)); r.removeFromTop (10); cardsArea = r;
        const int cw = cardsArea.getWidth() / 6; auto cr = cardsArea; for (auto& c : cards) c->setBounds (cr.removeFromLeft (cw));
        for (auto& v : viewports) v->setVisible (false);
    }
    else
    {
        simpleArea = {}; specArea = r.removeFromTop ((int) (r.getHeight() * 0.36f)); r.removeFromTop (8);
        auto tabs = r.removeFromTop (34); importBtn.setBounds (tabs.removeFromRight (190).reduced (3, 0)); const int tw = 150; for (auto& t : proTabs) { t.setBounds (tabs.removeFromLeft (tw).reduced (3, 0)); }
        r.removeFromTop (6); proArea = r;
        for (size_t k = 0; k < viewports.size(); ++k) { viewports[k]->setBounds (proArea); pages[k]->setSize (proArea.getWidth() - 14, pages[k]->preferredHeight()); viewports[k]->setVisible ((int) k == proPageIdx); }
    }
    spectrum.setBounds (specArea);
}

void CleanMixAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.13f), 0, 0, juce::Colours::transparentBlack, (float) getWidth() * 0.6f, (float) getHeight() * 0.5f, true)); g.fillRect (getLocalBounds());
    // logo
    g.setColour (accentHi); { juce::Path w; const float x0 = 22, cy = 32; w.startNewSubPath (x0, cy); const float pts[][2] = { {10,0},{16,-8},{22,14},{28,-18},{34,18},{40,-6},{46,0},{58,0} };
      for (auto& p : pts) w.lineTo (x0 + p[0], cy + p[1]); g.strokePath (w, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved)); }
    g.setColour (text); g.setFont (font (22.0f, true)); g.drawText ("CLEANMIX", 88, 12, 140, 30, juce::Justification::centredLeft);
    g.setColour (accent); g.drawText ("PRO", 88 + 124, 12, 60, 30, juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("MIX CLEANER & ENHANCER", 90, 38, 200, 14, juce::Justification::centredLeft);
    g.setColour (line); g.drawHorizontalLine (63, 0, (float) getWidth()); g.drawHorizontalLine (getHeight() - 58, 0, (float) getWidth());
    if (! isPro && ! simpleArea.isEmpty())
    {
        g.setColour (panel); g.fillRoundedRectangle (simpleArea.toFloat(), 16.0f); g.setColour (accent.withAlpha (0.5f)); g.drawRoundedRectangle (simpleArea.toFloat().reduced (0.5f), 16.0f, 1.2f);
        g.setColour (text); g.setFont (font (17.0f, true)); g.drawText (panelTitle, simpleArea.getX(), simpleArea.getY() + 14, simpleArea.getWidth(), 22, juce::Justification::centred);
        g.setColour (dim); g.setFont (font (12.0f)); g.drawText (panelSub, simpleArea.getX(), simpleArea.getY() + 36, simpleArea.getWidth(), 16, juce::Justification::centred);
        auto sumR = simpleArea.reduced (18, 0).withTop (sourceBtn[0].getBottom() + 12).withBottom (simpleArea.getBottom() - 12);
        g.setColour (panel2); g.fillRoundedRectangle (sumR.toFloat(), 10.0f);
        g.setColour (text); g.setFont (font (12.5f)); g.drawFittedText (summaryText, sumR.reduced (12, 8), juce::Justification::topLeft, 7, 0.95f);
    }
}
