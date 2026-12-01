#include "PluginEditor.h"

using namespace nt::ui;

namespace
{
constexpr int kW = 980, kH = 640;

juce::String pct (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; }
}

//==============================================================================
struct NovaTuneEditor::Content : public juce::Component, private juce::Timer
{
    explicit Content (NovaTuneProcessor& p)
        : proc (p), groups (p), pitch (p), orb (p),
          kSpeed (p.apvts, nt::ids::speed, "Speed", [] (double v) {
              return v < -0.05 ? "Hard " + juce::String (-v, 0) : juce::String (v, v < 10 ? 1 : 0) + " ms"; }),
          kStab (p.apvts, nt::ids::stab, "Stabilizer", pct),
          kAmount (p.apvts, nt::ids::amount, "Amount", pct),
          kHuman (p.apvts, nt::ids::human, "Humanize", pct),
          kVib (p.apvts, nt::ids::vib, "Vibrato", pct),
          kFormant (p.apvts, nt::ids::formant, "Formant", [] (double v) {
              return (v > 0.005 ? "+" : "") + juce::String (v, 1) + " st"; }),
          kRef (p.apvts, nt::ids::refA, "Ref A4", [] (double v) { return juce::String (v, 1) + " Hz"; }),
          kMix (p.apvts, nt::ids::mix, "Dry/Wet", pct),
          kOut (p.apvts, nt::ids::outGain, "Output", [] (double v) { return juce::String (v, 1) + " dB"; })
    {
        for (auto* c : std::initializer_list<juce::Component*> { &groups, &pitch, &orb, &kSpeed, &kStab, &kAmount,
                                                                &kHuman, &kVib, &kFormant, &kRef, &kMix, &kOut })
            addAndMakeVisible (c);

        auto setupCombo = [this] (juce::ComboBox& c, const juce::StringArray& items) {
            c.addItemList (items, 1);
            addAndMakeVisible (c);
        };
        setupCombo (keyBox, nt::keyNames());
        setupCombo (scaleBox, nt::scaleNames());
        setupCombo (rangeBox, nt::rangeNames());
        keyAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, nt::ids::key, keyBox);
        scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, nt::ids::scale, scaleBox);
        rangeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, nt::ids::range, rangeBox);

        midiBtn.setButtonText ("MIDI TARGET");
        midiBtn.setClickingTogglesState (true);
        addAndMakeVisible (midiBtn);
        midiAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, nt::ids::midi, midiBtn);

        // presets
        addAndMakeVisible (presetBox);
        refreshPresets();
        presetBox.onChange = [this] {
            const int id = presetBox.getSelectedId();
            if (id >= 1000)
                proc.loadUserPreset (presetBox.getText());
            else if (id > 0)
                proc.setCurrentProgram (id - 1);
        };
        prevBtn.setButtonText ("<");
        nextBtn.setButtonText (">");
        saveBtn.setButtonText ("SAVE");
        prevBtn.onClick = [this] { stepPreset (-1); };
        nextBtn.onClick = [this] { stepPreset (+1); };
        saveBtn.onClick = [this] { askSave(); };
        for (auto* b : { &prevBtn, &nextBtn, &saveBtn }) addAndMakeVisible (b);

        addAndMakeVisible (latLabel);
        addAndMakeVisible (shiftLabel);
        for (auto* l : { &latLabel, &shiftLabel })
        {
            l->setFont (font (12.0f, true));
            l->setColour (juce::Label::textColourId, dim);
        }
        shiftLabel.setJustificationType (juce::Justification::centredRight);
        latLabel.setJustificationType (juce::Justification::centredRight);

        startTimerHz (12);
        timerCallback();
    }

    void refreshPresets()
    {
        presetBox.clear (juce::dontSendNotification);
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            presetBox.addItem (proc.getProgramName (i), i + 1);
        const auto user = proc.getUserPresetNames();
        if (user.size() > 0)
        {
            presetBox.addSeparator();
            presetBox.addSectionHeading ("User");
            for (int i = 0; i < user.size(); ++i) presetBox.addItem (user[i], 1000 + i);
        }
        presetBox.setText ("Presets", juce::dontSendNotification);
    }

    void stepPreset (int dir)
    {
        const int n = presetBox.getNumItems();
        if (n == 0) return;
        int idx = presetBox.getSelectedItemIndex();
        if (idx < 0) idx = dir > 0 ? -1 : 0;
        for (int tries = 0; tries < n; ++tries)
        {
            idx = (idx + dir + n) % n;
            if (presetBox.getItemId (idx) > 0) break;
        }
        presetBox.setSelectedItemIndex (idx, juce::sendNotification);
    }

    void askSave()
    {
        auto* w = new juce::AlertWindow ("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", "", "");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Content> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result) {
            if (result == 1 && safe != nullptr)
            {
                const auto name = w->getTextEditorContents ("name");
                if (safe->proc.saveUserPreset (name))
                {
                    safe->refreshPresets();
                    safe->presetBox.setText (juce::File::createLegalFileName (name.trim()), juce::dontSendNotification);
                }
            }
        }), true);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);

        // header
        g.setColour (accent);
        g.fillRoundedRectangle (16.0f, 17.0f, 6.0f, 22.0f, 3.0f);
        g.setColour (textC);
        g.setFont (font (22.0f, true));
        g.drawText ("NOVATUNE", juce::Rectangle<int> (30, 10, 200, 36), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (10.5f, true));
        g.drawText ("REAL-TIME PITCH CORRECTION", juce::Rectangle<int> (30, 36, 220, 14), juce::Justification::centredLeft);

        // lower panel
        g.setColour (panel);
        g.fillRoundedRectangle (controlsArea.toFloat(), 10.0f);

        g.setColour (dim);
        g.setFont (font (10.0f, true));
        g.drawText ("KEY", keyBox.getX(), keyBox.getY() - 14, 60, 12, juce::Justification::centredLeft);
        g.drawText ("SCALE", scaleBox.getX(), scaleBox.getY() - 14, 80, 12, juce::Justification::centredLeft);
        g.drawText ("VOICE RANGE", rangeBox.getX(), rangeBox.getY() - 14, 120, 12, juce::Justification::centredLeft);
    }

    void resized() override
    {
        // header
        presetBox.setBounds (300, 14, 250, 30);
        prevBtn.setBounds (264, 14, 30, 30);
        nextBtn.setBounds (556, 14, 30, 30);
        saveBtn.setBounds (592, 14, 56, 30);
        latLabel.setBounds (660, 10, 150, 18);
        shiftLabel.setBounds (810, 10, 154, 18);

        // main row
        const int top = 60, mainH = 352;
        groups.setBounds (14, top, 40, mainH);
        pitch.setBounds (62, top, 622, mainH);
        orb.setBounds (692, top, 274, mainH);

        // controls
        controlsArea = { 14, top + mainH + 12, kW - 28, kH - (top + mainH + 12) - 14 };
        const int cy = controlsArea.getY(), cx = controlsArea.getX();

        keyBox.setBounds (cx + 16, cy + 30, 96, 28);
        scaleBox.setBounds (cx + 120, cy + 30, 150, 28);
        rangeBox.setBounds (cx + 16, cy + 84, 254, 28);
        midiBtn.setBounds (cx + 16, cy + 128, 254, 30);

        const int bigW = 128, bigH = controlsArea.getHeight() - 16;
        kSpeed.setBounds   (cx + 290, cy + 8, bigW, bigH);
        kStab.setBounds    (cx + 290 + bigW + 4, cy + 8, bigW, bigH);
        kAmount.setBounds  (cx + 290 + (bigW + 4) * 2, cy + 8, bigW, bigH);

        const int sx = cx + 290 + (bigW + 4) * 3 + 14;
        const int sw = 76, sh = (controlsArea.getHeight() - 16) / 2;
        kHuman.setBounds   (sx, cy + 8, sw, sh);
        kVib.setBounds     (sx + sw, cy + 8, sw, sh);
        kFormant.setBounds (sx + sw * 2, cy + 8, sw, sh);
        kRef.setBounds     (sx, cy + 8 + sh, sw, sh);
        kMix.setBounds     (sx + sw, cy + 8 + sh, sw, sh);
        kOut.setBounds     (sx + sw * 2, cy + 8 + sh, sw, sh);
    }

    void timerCallback() override
    {
        const float sr = (float) proc.getSampleRate();
        const int lat = proc.getLatency();
        latLabel.setText ("LATENCY  " + juce::String (sr > 0 ? 1000.0f * (float) lat / sr : 0.0f, 1) + " ms", juce::dontSendNotification);
        const float c = proc.getCore().meterShiftCents.load();
        shiftLabel.setText ("SHIFT  " + juce::String (c > 0.5f ? "+" : "") + juce::String (juce::roundToInt (c)) + " ct", juce::dontSendNotification);
        shiftLabel.setColour (juce::Label::textColourId, std::abs (c) > 1.0f ? accent : dim);
    }

    NovaTuneProcessor& proc;
    GroupPanel groups;
    PitchView  pitch;
    Orb        orb;
    Knob kSpeed, kStab, kAmount, kHuman, kVib, kFormant, kRef, kMix, kOut;
    juce::ComboBox keyBox, scaleBox, rangeBox, presetBox;
    juce::ToggleButton midiBtn;
    juce::TextButton prevBtn, nextBtn, saveBtn;
    juce::Label latLabel, shiftLabel;
    juce::Rectangle<int> controlsArea;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt, rangeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiAtt;
};

//==============================================================================
NovaTuneEditor::NovaTuneEditor (NovaTuneProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    content->setBounds (0, 0, kW, kH);

    constrainer.setFixedAspectRatio ((double) kW / (double) kH);
    constrainer.setSizeLimits (kW * 3 / 4, kH * 3 / 4, kW * 2, kH * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (kW, kH);
}

NovaTuneEditor::~NovaTuneEditor()
{
    setLookAndFeel (nullptr);
}

void NovaTuneEditor::resized()
{
    if (content != nullptr)
        content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) kW));
}
