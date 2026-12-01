#pragma once
#include "../PluginProcessor.h"
#include "NovaLookAndFeel.h"
#include <cmath>

namespace nt::ui
{
// The "Orb": pulses with the amount of correction and doubles as an X/Y pad for the
// built-in doubler (X = stereo width, Y = level).
class Orb : public juce::Component, private juce::Timer
{
public:
    explicit Orb (NovaTuneProcessor& p) : proc (p) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (panel);
        g.fillRoundedRectangle (b, 10.0f);

        const auto area = b.reduced (14.0f, 14.0f).withTrimmedTop (16.0f).withTrimmedBottom (22.0f);
        const float d = juce::jmin (area.getWidth(), area.getHeight());
        const auto c = area.getCentre();
        const float r = d * 0.5f;

        // glow
        const float a = 0.25f + 0.65f * act;
        juce::ColourGradient glow (accent.withAlpha (a), c.x, c.y, bg.withAlpha (0.0f), c.x + r * 1.25f, c.y, true);
        glow.addColour (0.55, accent2.withAlpha (a * 0.45f));
        g.setGradientFill (glow);
        g.fillEllipse (c.x - r * 1.25f, c.y - r * 1.25f, r * 2.5f, r * 2.5f);

        // body
        juce::ColourGradient body (panel2.brighter (0.4f), c.x - r * 0.3f, c.y - r * 0.4f, bg, c.x + r * 0.6f, c.y + r * 0.7f, true);
        g.setGradientFill (body);
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

        // rings
        for (int i = 0; i < 3; ++i)
        {
            const float ph = std::fmod (phase + (float) i / 3.0f, 1.0f);
            const float rr = r * (0.35f + 0.65f * ph);
            g.setColour (accent.withAlpha ((1.0f - ph) * (0.15f + 0.5f * act)));
            g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 1.5f);
        }
        g.setColour (line.brighter (0.3f));
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.2f);
        g.setColour (line.withAlpha (0.8f));
        g.drawLine (c.x - r, c.y, c.x + r, c.y, 1.0f);
        g.drawLine (c.x, c.y - r, c.x, c.y + r, 1.0f);

        // handle
        const auto hp = handlePos (c, r);
        g.setColour (accent.withAlpha (0.28f));
        g.fillEllipse (hp.x - 14.0f, hp.y - 14.0f, 28.0f, 28.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (hp.x - 6.0f, hp.y - 6.0f, 12.0f, 12.0f);
        g.setColour (accent);
        g.drawEllipse (hp.x - 6.0f, hp.y - 6.0f, 12.0f, 12.0f, 2.0f);

        g.setColour (dim);
        g.setFont (font (10.5f, true));
        g.drawText ("DOUBLER", b.withHeight (18.0f).translated (0, 4.0f), juce::Justification::centred);
        g.drawText ("width  >      level  ^", b.withTop (b.getBottom() - 22.0f), juce::Justification::centred);

        cx = c.x; cy = c.y; cr = r;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto* id : { nt::ids::dblWid, nt::ids::dblLvl })
            if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture();
        drag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
    void mouseUp (const juce::MouseEvent&) override
    {
        for (auto* id : { nt::ids::dblWid, nt::ids::dblLvl })
            if (auto* p = proc.apvts.getParameter (id)) p->endChangeGesture();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (auto* p = proc.apvts.getParameter (nt::ids::dblLvl)) p->setValueNotifyingHost (p->getDefaultValue());
    }

private:
    juce::Point<float> handlePos (juce::Point<float> c, float r) const
    {
        const float w = norm (nt::ids::dblWid), l = norm (nt::ids::dblLvl);
        const float s = r * 0.72f;
        return { c.x - s + 2.0f * s * w, c.y + s - 2.0f * s * l };
    }

    float norm (const char* id) const { return proc.apvts.getParameter (id)->getValue(); }

    void drag (const juce::MouseEvent& e)
    {
        const float s = cr * 0.72f;
        const float w = juce::jlimit (0.0f, 1.0f, (e.position.x - (cx - s)) / (2.0f * s));
        const float l = juce::jlimit (0.0f, 1.0f, ((cy + s) - e.position.y) / (2.0f * s));
        proc.apvts.getParameter (nt::ids::dblWid)->setValueNotifyingHost (w);
        proc.apvts.getParameter (nt::ids::dblLvl)->setValueNotifyingHost (l);
    }

    void timerCallback() override
    {
        const float cents = std::fabs (proc.getCore().meterShiftCents.load());
        const float target = juce::jlimit (0.0f, 1.0f, cents / 60.0f);
        act += (target - act) * 0.15f;
        phase = std::fmod (phase + 0.012f + 0.03f * act, 1.0f);
        repaint();
    }

    NovaTuneProcessor& proc;
    float act = 0.0f, phase = 0.0f, cx = 0.0f, cy = 0.0f, cr = 1.0f;
};
} // namespace nt::ui
