#pragma once
#include "PluginProcessor.h"
#include "UI/NovaLookAndFeel.h"
#include "UI/Orb.h"
#include "UI/PitchView.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace nt::ui
{
// Rotary knob with caption and value read-out, bound to a parameter.
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const char* id, const juce::String& cap,
          std::function<juce::String (double)> fmt)
        : caption (cap)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        // set explicitly: the text box is created before this component is parented to the editor's look-and-feel
        slider.setColour (juce::Slider::textBoxTextColourId, textC);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (slider);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
        auto* p = apvts.getParameter (id);
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.textFromValueFunction = std::move (fmt);        // after the attachment, which installs its own
        slider.updateText();
    }

    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (16)); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText (caption.toUpperCase(), getLocalBounds().removeFromBottom (16), juce::Justification::centred);
    }

private:
    juce::Slider slider;
    juce::String caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
};

// Group selector: 8 numbered pads on the left edge. Click again to leave the group.
class GroupPanel : public juce::Component, private juce::Timer
{
public:
    explicit GroupPanel (NovaTuneProcessor& p) : proc (p) { startTimerHz (10); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setColour (dim);
        g.setFont (font (9.5f, true));
        g.drawText ("GROUP", getLocalBounds().removeFromTop (22), juce::Justification::centred);

        const int cur = current();
        for (int i = 0; i < 8; ++i)
        {
            const auto r = pad (i);
            const bool on = cur == i + 1;
            g.setColour (on ? accent : panel2);
            g.fillEllipse (r);
            g.setColour (on ? accent : line);
            g.drawEllipse (r, 1.2f);
            g.setColour (on ? bg : textC);
            g.setFont (font (13.0f, true));
            g.drawText (juce::String (i + 1), r.toNearestInt(), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 8; ++i)
            if (pad (i).contains (e.position))
            {
                const int v = current() == i + 1 ? 0 : i + 1;
                if (auto* p = proc.apvts.getParameter (nt::ids::group))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
                    p->endChangeGesture();
                }
                repaint();
                return;
            }
    }

private:
    int current() const { return (int) proc.apvts.getRawParameterValue (nt::ids::group)->load(); }
    juce::Rectangle<float> pad (int i) const
    {
        const float d = (float) getWidth() - 10.0f;
        const float step = ((float) getHeight() - 30.0f) / 8.0f;
        return { 5.0f, 26.0f + step * (float) i + (step - d) * 0.5f, d, d };
    }
    void timerCallback() override { repaint(); }

    NovaTuneProcessor& proc;
};
} // namespace nt::ui

//==============================================================================
class NovaTuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NovaTuneEditor (NovaTuneProcessor&);
    ~NovaTuneEditor() override;

    void resized() override;

private:
    struct Content;
    void timerCallback() override {}

    NovaTuneProcessor& proc;
    nt::ui::NovaLookAndFeel laf;
    std::unique_ptr<Content> content;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaTuneEditor)
};
