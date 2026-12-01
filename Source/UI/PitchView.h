#pragma once
#include "../PluginProcessor.h"
#include "NovaLookAndFeel.h"
#include <array>
#include <cmath>

namespace nt::ui
{
// Piano keys (click = toggle note in the scale), scrolling before/after pitch curves
// and two "HeatMaps" (where the pitch spends its time, before and after correction).
class PitchView : public juce::Component, private juce::Timer
{
public:
    explicit PitchView (NovaTuneProcessor& p) : proc (p)
    {
        hist.resize (kHist);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (panel);
        g.fillRoundedRectangle (bounds, 10.0f);

        const auto mask = currentMask();
        const float keyW = 50.0f, heatW = 26.0f, gap = 6.0f;
        const auto inner = bounds.reduced (8.0f, 8.0f);
        const float top = inner.getY() + 14.0f, bot = inner.getBottom();
        const float H = bot - top;

        const auto keysR = juce::Rectangle<float> (inner.getX(), top, keyW, H);
        const auto heatR2 = juce::Rectangle<float> (inner.getRight() - heatW, top, heatW, H);
        const auto heatR1 = juce::Rectangle<float> (heatR2.getX() - gap - heatW, top, heatW, H);
        const auto plotR = juce::Rectangle<float> (keysR.getRight() + 4.0f, top, heatR1.getX() - gap - keysR.getRight() - 4.0f, H);

        const float lowM  = center - span * 0.5f;
        const float highM = center + span * 0.5f;
        auto yOf = [&] (float m) { return top + (highM - m) / span * H; };

        // ---- plot lanes
        g.saveState();
        g.reduceClipRegion (plotR.toNearestInt());
        g.setColour (bg);
        g.fillRect (plotR);
        for (int n = (int) std::floor (lowM) - 1; n <= (int) std::ceil (highM) + 1; ++n)
        {
            const int pc = ((n % 12) + 12) % 12;
            const float y0 = yOf ((float) n + 0.5f), y1 = yOf ((float) n - 0.5f);
            if (mask[(size_t) pc])
            {
                g.setColour (accent.withAlpha (0.075f));
                g.fillRect (plotR.getX(), y0, plotR.getWidth(), y1 - y0);
                g.setColour (accent.withAlpha (0.20f));
                g.drawHorizontalLine ((int) yOf ((float) n), plotR.getX(), plotR.getRight());
            }
            else if (isBlack (pc))
            {
                g.setColour (juce::Colours::black.withAlpha (0.18f));
                g.fillRect (plotR.getX(), y0, plotR.getWidth(), y1 - y0);
            }
            if (pc == 0)
            {
                g.setColour (line.withAlpha (0.8f));
                g.drawHorizontalLine ((int) y1, plotR.getX(), plotR.getRight());
            }
        }

        // ---- curves
        const int N = juce::jmin (kWindow, count);
        if (N > 2)
        {
            const int stride = 3;
            juce::Path before, after;
            bool inB = false;
            for (int age = N - 1; age >= 0; age -= stride)
            {
                const auto& f = hist[(size_t) ((head - 1 - age + kHist * 2) % kHist)];
                const float x = plotR.getRight() - (float) age / (float) kWindow * plotR.getWidth();
                if (! f.voiced) { inB = false; continue; }
                const float yb = yOf (f.midiIn), ya = yOf (f.midiOut);
                if (! inB) { before.startNewSubPath (x, yb); after.startNewSubPath (x, ya); inB = true; }
                else       { before.lineTo (x, yb);          after.lineTo (x, ya); }
            }
            const auto st = juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (accent2.withAlpha (0.65f));
            g.strokePath (before, st);
            g.setColour (accent.withAlpha (0.20f));
            g.strokePath (after, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (after, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.restoreState();

        // ---- keys
        g.saveState();
        g.reduceClipRegion (keysR.toNearestInt());
        for (int n = (int) std::floor (lowM) - 1; n <= (int) std::ceil (highM) + 1; ++n)
        {
            const int pc = ((n % 12) + 12) % 12;
            const float y0 = yOf ((float) n + 0.5f), y1 = yOf ((float) n - 0.5f);
            const bool blk = isBlack (pc);
            g.setColour (blk ? juce::Colour (0xff10131c) : juce::Colour (0xff2b3350));
            g.fillRect (keysR.getX(), y0, keysR.getWidth() * (blk ? 0.66f : 1.0f), y1 - y0);
            g.setColour (bg);
            g.drawHorizontalLine ((int) y1, keysR.getX(), keysR.getRight());
            if (mask[(size_t) pc])
            {
                g.setColour (accent);
                g.fillRect (keysR.getRight() - 4.0f, y0 + 1.0f, 4.0f, y1 - y0 - 1.0f);
            }
            if (pc == 0)
            {
                g.setColour (mask[(size_t) pc] ? accent : dim);
                g.setFont (font (10.5f, true));
                g.drawText ("C" + juce::String (n / 12 - 1), juce::Rectangle<float> (keysR.getRight() - 34.0f, y0, 28.0f, y1 - y0),
                            juce::Justification::centredRight);
            }
        }
        g.restoreState();

        // ---- heat maps
        drawHeat (g, heatR1, heat[0], accent2, yOf);
        drawHeat (g, heatR2, heat[1], accent, yOf);

        g.setColour (dim);
        g.setFont (font (10.5f, true));
        g.drawText ("KEYS", juce::Rectangle<float> (keysR.getX(), inner.getY(), keyW, 14.0f), juce::Justification::centred);
        g.drawText ("PITCH   before  /  after", juce::Rectangle<float> (plotR.getX(), inner.getY(), plotR.getWidth(), 14.0f), juce::Justification::centredLeft);
        g.drawText ("IN", juce::Rectangle<float> (heatR1.getX(), inner.getY(), heatW, 14.0f), juce::Justification::centred);
        g.drawText ("OUT", juce::Rectangle<float> (heatR2.getX(), inner.getY(), heatW, 14.0f), juce::Justification::centred);

        keysArea = keysR;
        plotTop = top; plotH = H;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! keysArea.contains (e.position)) return;
        const float highM = center + span * 0.5f;
        const float m = highM - (e.position.y - plotTop) / plotH * span;
        toggleNote ((((int) std::lround (m)) % 12 + 12) % 12);
    }

private:
    static constexpr int kHist = 4096, kWindow = 3000;
    static constexpr float span = 30.0f;
    static constexpr int kBinsPerSemi = 6, kMinMidi = 24, kMaxMidi = 108;
    static constexpr int kBins = (kMaxMidi - kMinMidi) * kBinsPerSemi;

    static bool isBlack (int pc) { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

    std::array<bool, 12> currentMask() const
    {
        auto& a = proc.apvts;
        const int scale = (int) a.getRawParameterValue (nt::ids::scale)->load();
        if (scale == nt::kScaleCustom)
        {
            std::array<bool, 12> m {};
            for (int i = 0; i < 12; ++i) m[(size_t) i] = a.getRawParameterValue (nt::ids::note[i])->load() > 0.5f;
            return m;
        }
        return nt::scaleMask (scale, (int) a.getRawParameterValue (nt::ids::key)->load());
    }

    void setParam (const char* id, float v)
    {
        if (auto* p = proc.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    }

    void toggleNote (int pc)
    {
        auto m = currentMask();
        m[(size_t) pc] = ! m[(size_t) pc];
        for (int i = 0; i < 12; ++i) setParam (nt::ids::note[i], m[(size_t) i] ? 1.0f : 0.0f);
        setParam (nt::ids::scale, (float) nt::kScaleCustom);
    }

    template <typename YOf>
    void drawHeat (juce::Graphics& g, juce::Rectangle<float> r, const std::array<float, kBins>& h,
                   juce::Colour c, YOf&& yOf)
    {
        g.setColour (bg);
        g.fillRect (r);
        g.saveState();
        g.reduceClipRegion (r.toNearestInt());
        const float lowM = center - span * 0.5f, highM = center + span * 0.5f;
        const int b0 = juce::jmax (0, (int) ((lowM - kMinMidi) * kBinsPerSemi) - 1);
        const int b1 = juce::jmin (kBins - 1, (int) ((highM - kMinMidi) * kBinsPerSemi) + 1);
        const float norm = 1.0f / (heatMax * 0.85f + 1.0e-6f);
        const float step = 1.0f / (2.0f * (float) kBinsPerSemi);
        for (int b = b0; b <= b1; ++b)
        {
            const float v = std::pow (juce::jlimit (0.0f, 1.0f, h[(size_t) b] * norm), 0.6f);
            if (v < 0.02f) continue;
            const float m = (float) kMinMidi + (float) b / (float) kBinsPerSemi;
            const float y0 = yOf (m + step), y1 = yOf (m - step);
            g.setColour (c.withAlpha (v).interpolatedWith (juce::Colours::white, v * v * 0.35f).withAlpha (v));
            g.fillRect (r.getX() + 1.0f, y0, r.getWidth() - 2.0f, juce::jmax (1.0f, y1 - y0 + 0.5f));
        }
        g.restoreState();
    }

    void addBlob (std::array<float, kBins>& h, float midi)
    {
        const float pos = (midi - (float) kMinMidi) * (float) kBinsPerSemi;
        const int c = (int) std::lround (pos);
        for (int b = c - 3; b <= c + 3; ++b)
        {
            if (b < 0 || b >= kBins) continue;
            const float d = ((float) b - pos) / 1.2f;
            h[(size_t) b] += std::exp (-d * d);
        }
    }

    void timerCallback() override
    {
        auto& ring = proc.getCore().uiFrames();
        nt::UiFrame f;
        int got = 0;
        float lastVoicedOut = 0.0f;
        bool any = false;
        while (ring.pop (f))
        {
            hist[(size_t) head] = f;
            head = (head + 1) % kHist;
            count = juce::jmin (count + 1, kHist - 1);
            ++got;
            if (f.voiced)
            {
                addBlob (heat[0], f.midiIn);
                addBlob (heat[1], f.midiOut);
                lastVoicedOut = f.midiOut;
                any = true;
            }
        }

        if (any)
        {
            if (! haveCenter) { centerTarget = lastVoicedOut; center = lastVoicedOut; haveCenter = true; }
            centerTarget += (lastVoicedOut - centerTarget) * 0.02f;
        }
        center += (centerTarget - center) * 0.04f;
        center = juce::jlimit ((float) kMinMidi + span * 0.5f, (float) kMaxMidi - span * 0.5f, center);

        float mx = 0.0f;
        for (int k = 0; k < 2; ++k)
            for (auto& v : heat[(size_t) k]) { v *= 0.985f; mx = juce::jmax (mx, v); }
        heatMax = juce::jmax (mx, heatMax * 0.997f);
        if (got > 0 || any) repaint();
        else if (++idleTicks % 3 == 0) repaint();
    }

    NovaTuneProcessor& proc;
    std::vector<nt::UiFrame> hist;
    int head = 0, count = 0, idleTicks = 0;
    float center = 60.0f, centerTarget = 60.0f, heatMax = 0.1f;
    bool haveCenter = false;
    std::array<std::array<float, kBins>, 2> heat {};
    juce::Rectangle<float> keysArea;
    float plotTop = 0.0f, plotH = 1.0f;
};
} // namespace nt::ui
