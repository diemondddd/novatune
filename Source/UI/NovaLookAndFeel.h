#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace nt::ui
{
inline const juce::Colour bg      { 0xff0b0d13 };
inline const juce::Colour panel   { 0xff131722 };
inline const juce::Colour panel2  { 0xff1b2131 };
inline const juce::Colour line    { 0xff283049 };
inline const juce::Colour textC   { 0xffe4eaf8 };
inline const juce::Colour dim     { 0xff7d88a3 };
inline const juce::Colour accent  { 0xff2df0c6 };
inline const juce::Colour accent2 { 0xff8f7bff };
inline const juce::Colour hot     { 0xffff6b9a };

inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

class NovaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NovaLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::Slider::textBoxTextColourId, textC);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.35f));
        setColour (juce::Label::textColourId, textC);
        setColour (juce::ComboBox::textColourId, textC);
        setColour (juce::PopupMenu::backgroundColourId, panel2);
        setColour (juce::PopupMenu::textColourId, textC);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TextButton::textColourOffId, textC);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, textC);
        setColour (juce::AlertWindow::outlineColourId, line);
        setColour (juce::TextEditor::backgroundColourId, panel2);
        setColour (juce::TextEditor::textColourId, textC);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::TextEditor::focusedOutlineColourId, accent);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return font (12.0f); }
    juce::Font getPopupMenuFont() override { return font (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (12.5f, true); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        const auto  c = b.getCentre();
        const float r = d * 0.5f;
        const float thick = juce::jmax (3.0f, r * 0.13f);
        const float arcR  = r - thick * 0.6f;
        const float angle = a0 + pos * (a1 - a0);

        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
        g.setColour (line);
        g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && std::abs (s.getSkewFactor() - 1.0) < 1.0e-6;
        float from = a0;
        if (bipolar) from = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
        juce::Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (accent.withAlpha (0.22f));
        g.strokePath (val, juce::PathStrokeType (thick * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float kr = arcR - thick * 1.3f;
        juce::ColourGradient body (panel2.brighter (0.25f), c.x, c.y - kr, panel.darker (0.3f), c.x, c.y + kr, false);
        g.setGradientFill (body);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (line.brighter (0.2f));
        g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

        juce::Path p;
        p.addRoundedRectangle (-1.7f, -kr * 0.92f, 3.4f, kr * 0.46f, 1.6f);
        g.setColour (textC);
        g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (panel2);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (box.hasKeyboardFocus (true) ? accent : line);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        juce::Path arrow;
        const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
        arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (dim);
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? accent.withAlpha (0.35f) : hi ? panel2.brighter (0.15f) : panel2);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (line);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hi, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        g.setColour (on ? accent.withAlpha (0.9f) : (hi ? panel2.brighter (0.15f) : panel2));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (on ? accent : line);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (on ? bg : textC);
        g.setFont (font (12.5f, true));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
};
} // namespace nt::ui
