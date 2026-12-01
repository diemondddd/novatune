#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace nt::ids
{
inline constexpr const char* key     = "key";
inline constexpr const char* scale   = "scale";
inline constexpr const char* speed   = "speed";
inline constexpr const char* stab    = "stab";
inline constexpr const char* amount  = "amount";
inline constexpr const char* human   = "human";
inline constexpr const char* vib     = "vib";
inline constexpr const char* formant = "formant";
inline constexpr const char* range   = "range";
inline constexpr const char* refA    = "refa";
inline constexpr const char* midi    = "midimode";
inline constexpr const char* mix     = "mix";
inline constexpr const char* outGain = "outgain";
inline constexpr const char* dblLvl  = "dbllevel";
inline constexpr const char* dblWid  = "dblwidth";
inline constexpr const char* group   = "group";
inline const char* const note[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
} // namespace nt::ids

namespace nt
{
inline const juce::StringArray& keyNames()
{
    static const juce::StringArray a { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return a;
}

inline const juce::StringArray& scaleNames()
{
    static const juce::StringArray a { "Chromatic", "Major", "Minor", "Harmonic Minor", "Dorian", "Phrygian",
                                       "Lydian", "Mixolydian", "Pentatonic Major", "Pentatonic Minor", "Blues", "Custom" };
    return a;
}

inline constexpr int kScaleCustom = 11;

inline const juce::StringArray& rangeNames()
{
    static const juce::StringArray a { "High voice (>= 120 Hz, low latency)", "Normal voice (>= 80 Hz)", "Low voice (>= 50 Hz, high latency)" };
    return a;
}
inline float rangeMinHz (int idx) { static const float v[3] { 120.0f, 80.0f, 50.0f }; return v[juce::jlimit (0, 2, idx)]; }

// semitone offsets from the root for every preset scale
inline std::array<bool, 12> scaleMask (int scale, int key)
{
    static const int sc[11][12] = {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },   // chromatic
        { 0, 2, 4, 5, 7, 9, 11, -1, -1, -1, -1, -1 },
        { 0, 2, 3, 5, 7, 8, 10, -1, -1, -1, -1, -1 },
        { 0, 2, 3, 5, 7, 8, 11, -1, -1, -1, -1, -1 },
        { 0, 2, 3, 5, 7, 9, 10, -1, -1, -1, -1, -1 },
        { 0, 1, 3, 5, 7, 8, 10, -1, -1, -1, -1, -1 },
        { 0, 2, 4, 6, 7, 9, 11, -1, -1, -1, -1, -1 },
        { 0, 2, 4, 5, 7, 9, 10, -1, -1, -1, -1, -1 },
        { 0, 2, 4, 7, 9, -1, -1, -1, -1, -1, -1, -1 },
        { 0, 3, 5, 7, 10, -1, -1, -1, -1, -1, -1, -1 },
        { 0, 3, 5, 6, 7, 10, -1, -1, -1, -1, -1, -1 } };
    std::array<bool, 12> m {};
    scale = juce::jlimit (0, 10, scale);
    for (int i = 0; i < 12; ++i)
        if (sc[scale][i] >= 0)
            m[(size_t) ((sc[scale][i] + key) % 12)] = true;
    return m;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pid = [] (const char* s) { return ParameterID { s, 1 }; };

    l.add (std::make_unique<AudioParameterChoice> (pid (ids::key), "Key", keyNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (pid (ids::scale), "Scale", scaleNames(), 0));
    for (int i = 0; i < 12; ++i)
        l.add (std::make_unique<AudioParameterBool> (pid (ids::note[i]), "Note " + keyNames()[i], true));

    l.add (std::make_unique<AudioParameterFloat> (pid (ids::speed), "Speed",
           NormalisableRange<float> (-100.0f, 400.0f, 0.1f, 0.5f, false), 25.0f,
           AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::stab), "Stabilizer",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::amount), "Amount",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::human), "Humanize",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::vib), "Vibrato",
           NormalisableRange<float> (0.0f, 2.0f, 0.001f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::formant), "Formant",
           NormalisableRange<float> (-5.0f, 5.0f, 0.01f), 0.0f,
           AudioParameterFloatAttributes().withLabel ("st")));
    l.add (std::make_unique<AudioParameterChoice> (pid (ids::range), "Voice Range", rangeNames(), 1));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::refA), "Reference A4",
           NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
           AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterBool> (pid (ids::midi), "MIDI Target", false));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::mix), "Dry/Wet",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::outGain), "Output",
           NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
           AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::dblLvl), "Doubler Level",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (pid (ids::dblWid), "Doubler Width",
           NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.7f));
    l.add (std::make_unique<AudioParameterChoice> (pid (ids::group), "Group",
           StringArray { "Off", "1", "2", "3", "4", "5", "6", "7", "8" }, 0));
    return l;
}
} // namespace nt
