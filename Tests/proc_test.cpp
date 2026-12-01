// Full-processor test: parameters -> scale/MIDI logic -> audio.  proc_test in.raw out.raw mode
//   mode 0 = chromatic hard tune, 1 = C major pentatonic hard tune, 2 = MIDI target G
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static void setP (NovaTuneProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

int main (int, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    NovaTuneProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    std::fprintf (stderr, "latency reported: %d\n", proc.getLatencySamples());

    const int mode = std::atoi (argv[3]);
    setP (proc, nt::ids::speed, 0.0f);
    setP (proc, nt::ids::stab, 0.3f);
    setP (proc, nt::ids::vib, 0.0f);
    setP (proc, nt::ids::human, 0.0f);
    if (mode == 1) { setP (proc, nt::ids::key, 0.0f); setP (proc, nt::ids::scale, 8.0f); }   // C, Pentatonic Major
    if (mode == 2) setP (proc, nt::ids::midi, 1.0f);

    FILE* f = std::fopen (argv[1], "rb");
    std::vector<float> in; float tmp[4096]; size_t n;
    while ((n = std::fread (tmp, sizeof (float), 4096, f)) > 0) in.insert (in.end(), tmp, tmp + n);
    std::fclose (f);

    std::vector<float> out (in.size());
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    if (mode == 2) midi.addEvent (juce::MidiMessage::noteOn (1, 55, (juce::uint8) 100), 0);

    for (size_t i = 0; i < in.size(); i += 512)
    {
        const int m = (int) std::min<size_t> (512, in.size() - i);
        buf.setSize (2, m, false, false, true);
        for (int s = 0; s < m; ++s) { buf.setSample (0, s, in[i + (size_t) s]); buf.setSample (1, s, in[i + (size_t) s]); }
        proc.processBlock (buf, midi);
        midi.clear();
        for (int s = 0; s < m; ++s) out[i + (size_t) s] = buf.getSample (0, s);
    }
    f = std::fopen (argv[2], "wb");
    std::fwrite (out.data(), sizeof (float), out.size(), f);
    std::fclose (f);
    return 0;
}
