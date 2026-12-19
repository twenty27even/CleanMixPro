#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
const juce::Colour bg      { 0xff0d0b14 }, panel   { 0xff15121f }, panel2 { 0xff1c1829 }, line { 0xff2c2742 };
const juce::Colour accent  { 0xff8b5cf6 }, accentHi{ 0xffb99cff }, accentLo{ 0xff5b3bb0 };
const juce::Colour text    { 0xffe9e7f2 }, dim     { 0xff8b86a0 }, ok { 0xff6fd3a0 }, warn { 0xffe5646e };

inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h).withStyle (bold ? "Bold" : "Regular"));
}

class CmpLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CmpLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::backgroundColourId, panel2); setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, line); setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::PopupMenu::backgroundColourId, panel); setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accentLo);
        setColour (juce::ScrollBar::thumbColourId, line);
        setDefaultSansSerifTypefaceName ("Segoe UI");
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f, cx = b.getCentreX(), cy = b.getCentreY(), ang = a0 + pos * (a1 - a0);
        const float tr = r - 2.5f;
        juce::Path track; track.addCentredArc (cx, cy, tr, tr, 0, a0, a1, true);
        g.setColour (line); g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (cx, cy, tr, tr, 0, a0, ang, true);
        g.setGradientFill (juce::ColourGradient (accentLo, cx - r, cy + r, accentHi, cx + r, cy - r, false));
        g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float kr = r - 9.0f;
        g.setGradientFill (juce::ColourGradient (panel2.brighter (0.15f), cx, cy - kr, bg, cx, cy + kr, false));
        g.fillEllipse (cx - kr, cy - kr, kr * 2, kr * 2);
        g.setColour (line.brighter (0.2f)); g.drawEllipse (cx - kr, cy - kr, kr * 2, kr * 2, 1.0f);
        juce::Path p; p.addRoundedRectangle (-1.3f, -kr + 3.0f, 2.6f, kr * 0.45f, 1.0f);
        g.setColour (text); g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cx, cy));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, const juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float cy = (float) y + (float) h * 0.5f, tx0 = (float) x + 6.0f, tx1 = (float) (x + w) - 6.0f;
        g.setColour (line); g.fillRoundedRectangle (tx0, cy - 2.5f, tx1 - tx0, 5.0f, 2.5f);
        const float px = juce::jlimit (tx0, tx1, pos);
        g.setGradientFill (juce::ColourGradient (accentLo, tx0, cy, accentHi, tx1, cy, false));
        g.fillRoundedRectangle (tx0, cy - 2.5f, px - tx0, 5.0f, 2.5f);
        g.setColour (s.isEnabled() ? text : dim); g.fillEllipse (px - 6.5f, cy - 6.5f, 13.0f, 13.0f);
        g.setColour (accent); g.drawEllipse (px - 6.5f, cy - 6.5f, 13.0f, 13.0f, 1.5f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hl, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const float sw = 34.0f, sh = 18.0f, sy = r.getCentreY() - sh * 0.5f; const bool on = b.getToggleState();
        const auto pill = juce::Rectangle<float> (r.getX() + 2.0f, sy, sw, sh);
        g.setColour (on ? accent : line); g.fillRoundedRectangle (pill, sh * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.7f));
        g.fillEllipse (pill.getX() + (on ? sw - sh + 2.0f : 2.0f), sy + 2.0f, sh - 4.0f, sh - 4.0f);
        if (b.getButtonText().isNotEmpty())
        {
            g.setColour (hl ? text : text.withAlpha (0.9f)); g.setFont (font (13.0f));
            g.drawText (b.getButtonText(), (int) (pill.getRight() + 8.0f), (int) r.getY(), (int) (r.getWidth() - sw - 12.0f), (int) r.getHeight(), juce::Justification::centredLeft, true);
        }
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hl, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f); const bool on = b.getToggleState();
        if (on) g.setGradientFill (juce::ColourGradient (accent, r.getX(), r.getY(), accentLo, r.getRight(), r.getBottom(), false));
        else    g.setColour (down ? panel : (hl ? panel2.brighter (0.1f) : panel2));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (on ? accentHi.withAlpha (0.6f) : line); g.drawRoundedRectangle (r, 9.0f, 1.0f);
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.5f, true); }
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (l.isBeingEdited()) { LookAndFeel_V4::drawLabel (g, l); return; }
        g.setColour (l.findColour (juce::Label::textColourId)); g.setFont (getLabelFont (l));
        g.drawText (l.getText(), l.getLocalBounds().reduced (2, 0), l.getJustificationType(), true);
    }
    juce::Font getLabelFont (juce::Label&) override { return font (12.5f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getPopupMenuFont() override { return font (13.5f); }
};
} // namespace ui
