#pragma once
#include "Dsp/TunerCore.h"
#include "GroupManager.h"
#include "Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>

class NovaTuneProcessor : public juce::AudioProcessor,
                          private juce::AsyncUpdater,
                          private juce::Timer,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    NovaTuneProcessor();
    ~NovaTuneProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NovaTune"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- used by the editor
    juce::AudioProcessorValueTreeState apvts;
    nt::TunerCore& getCore() { return core; }
    int  getLatency() const { return core.latency(); }

    juce::StringArray getUserPresetNames() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    juce::File getUserPresetDir() const;
    void applyFactoryPreset (int index);

private:
    void parameterChanged (const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void syncGroups();

    float real (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void  setReal (const char* id, float v);

    nt::TunerCore core;
    double currentSampleRate = 44100.0;
    std::atomic<bool> rangeDirty { false };
    int currentProgram = 0;

    // MIDI target (last-note priority)
    std::array<int, 16> held {};
    int numHeld = 0;

    // group sync (message thread only)
    int lastGroup = 0;
    uint32_t seenVersion = 0;
    std::vector<float> lastApplied;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaTuneProcessor)
};
