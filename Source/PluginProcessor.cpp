#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

namespace I = nt::ids;

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> p = {
        { "Init",         { { I::speed, 25.f }, { I::stab, 0.35f }, { I::amount, 1.f }, { I::human, 0.2f }, { I::vib, 1.f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.f }, { I::dblWid, 0.7f } } },
        { "Natural",      { { I::speed, 110.f }, { I::stab, 0.40f }, { I::amount, 0.9f }, { I::human, 0.55f }, { I::vib, 1.f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.f } } },
        { "Subtle Fix",   { { I::speed, 190.f }, { I::stab, 0.25f }, { I::amount, 0.65f }, { I::human, 0.7f }, { I::vib, 1.f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.f } } },
        { "Pop",          { { I::speed, 35.f }, { I::stab, 0.35f }, { I::amount, 1.f }, { I::human, 0.2f }, { I::vib, 1.f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.12f }, { I::dblWid, 0.8f } } },
        { "Hard Tune",    { { I::speed, 0.f }, { I::stab, 0.5f }, { I::amount, 1.f }, { I::human, 0.f }, { I::vib, 0.f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.f } } },
        { "Trap",         { { I::speed, -40.f }, { I::stab, 0.7f }, { I::amount, 1.f }, { I::human, 0.f }, { I::vib, 0.15f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.28f }, { I::dblWid, 0.9f } } },
        { "Robot",        { { I::speed, -100.f }, { I::stab, 1.f }, { I::amount, 1.f }, { I::human, 0.f }, { I::vib, 0.f },
                            { I::formant, -1.5f }, { I::mix, 1.f }, { I::dblLvl, 0.f } } },
        { "Choir",        { { I::speed, 60.f }, { I::stab, 0.5f }, { I::amount, 1.f }, { I::human, 0.3f }, { I::vib, 1.2f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.7f }, { I::dblWid, 1.f } } },
        { "Wide Double",  { { I::speed, 30.f }, { I::stab, 0.4f }, { I::amount, 1.f }, { I::human, 0.25f }, { I::vib, 0.8f },
                            { I::formant, 0.f }, { I::mix, 1.f }, { I::dblLvl, 0.55f }, { I::dblWid, 0.95f } } },
    };
    return p;
}

// parameters that are linked between grouped instances
const std::vector<const char*>& syncedIds()
{
    static const std::vector<const char*> v = [] {
        std::vector<const char*> r { I::key, I::scale };
        for (int i = 0; i < 12; ++i) r.push_back (I::note[i]);
        for (auto* s : { I::speed, I::stab, I::amount, I::human, I::vib, I::formant, I::range, I::refA, I::midi })
            r.push_back (s);
        return r;
    }();
    return v;
}
} // namespace

//==============================================================================
NovaTuneProcessor::NovaTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", nt::createLayout())
{
    apvts.addParameterListener (nt::ids::range, this);
    core.prepare (44100.0, nt::rangeMinHz ((int) real (nt::ids::range)));
    startTimerHz (20);
}

NovaTuneProcessor::~NovaTuneProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    apvts.removeParameterListener (nt::ids::range, this);
}

void NovaTuneProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    core.prepare (sampleRate, nt::rangeMinHz ((int) real (nt::ids::range)));
    setLatencySamples (core.latency());
    numHeld = 0;
}

bool NovaTuneProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

void NovaTuneProcessor::parameterChanged (const juce::String& id, float)
{
    if (id == nt::ids::range)
    {
        rangeDirty = true;
        triggerAsyncUpdate();
    }
}

void NovaTuneProcessor::handleAsyncUpdate()
{
    if (! rangeDirty.exchange (false)) return;
    suspendProcessing (true);
    core.prepare (currentSampleRate, nt::rangeMinHz ((int) real (nt::ids::range)));
    setLatencySamples (core.latency());
    suspendProcessing (false);
}

//==============================================================================
void NovaTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i] == n) { held[(size_t) i] = held[(size_t) --numHeld]; break; }
            if (numHeld < (int) held.size()) held[(size_t) numHeld++] = n;
        }
        else if (m.isNoteOff())
        {
            const int n = m.getNoteNumber();
            // keep order (last-note priority)
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i] == n)
                {
                    for (int j = i; j + 1 < numHeld; ++j) held[(size_t) j] = held[(size_t) j + 1];
                    --numHeld;
                    break;
                }
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            numHeld = 0;
    }

    const int numCh = buffer.getNumChannels();
    const int n     = buffer.getNumSamples();
    if (numCh == 0 || n == 0) return;

    nt::TunerParams P;
    const int key   = (int) real (nt::ids::key);
    const int scale = (int) real (nt::ids::scale);
    if (scale == nt::kScaleCustom)
        for (int i = 0; i < 12; ++i) P.corr.mask[(size_t) i] = real (nt::ids::note[i]) > 0.5f;
    else
        P.corr.mask = nt::scaleMask (scale, key);

    P.corr.refA       = real (nt::ids::refA);
    P.corr.speedMs    = real (nt::ids::speed);
    P.corr.amount     = real (nt::ids::amount);
    P.corr.stabilizer = real (nt::ids::stab);
    P.corr.humanize   = real (nt::ids::human);
    P.corr.vibrato    = real (nt::ids::vib);
    P.corr.midiMode   = real (nt::ids::midi) > 0.5f;
    P.corr.heldNote   = numHeld > 0 ? held[(size_t) numHeld - 1] : -1;
    P.formantSemis    = real (nt::ids::formant);
    P.mix             = real (nt::ids::mix);
    P.outGain         = juce::Decibels::decibelsToGain (real (nt::ids::outGain));
    P.dblLevel        = real (nt::ids::dblLvl);
    P.dblWidth        = real (nt::ids::dblWid);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    core.process (L, R, L, R, n, P);

    for (int ch = 2; ch < numCh; ++ch)
        buffer.clear (ch, 0, n);
}

//==============================================================================
juce::AudioProcessorEditor* NovaTuneProcessor::createEditor() { return new NovaTuneEditor (*this); }

int NovaTuneProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String NovaTuneProcessor::getProgramName (int i)
{
    const auto& p = factoryPresets();
    return juce::isPositiveAndBelow (i, (int) p.size()) ? juce::String (p[(size_t) i].name) : juce::String();
}
void NovaTuneProcessor::setCurrentProgram (int i)
{
    if (juce::isPositiveAndBelow (i, getNumPrograms())) { currentProgram = i; applyFactoryPreset (i); }
}

void NovaTuneProcessor::setReal (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void NovaTuneProcessor::applyFactoryPreset (int index)
{
    const auto& all = factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) all.size())) return;
    for (const auto& kv : all[(size_t) index].values)
        setReal (kv.first, kv.second);
}

//==============================================================================
juce::File NovaTuneProcessor::getUserPresetDir() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("NovaTune").getChildFile ("Presets");
}

juce::StringArray NovaTuneProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : getUserPresetDir().findChildFiles (juce::File::findFiles, false, "*.xml"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool NovaTuneProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto dir = getUserPresetDir();
    if (! dir.createDirectory().wasOk()) return false;
    if (auto xml = apvts.copyState().createXml())
        return xml->writeTo (dir.getChildFile (clean + ".xml"));
    return false;
}

bool NovaTuneProcessor::loadUserPreset (const juce::String& name)
{
    auto f = getUserPresetDir().getChildFile (name + ".xml");
    if (auto xml = juce::XmlDocument::parse (f))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            return true;
        }
    return false;
}

//==============================================================================
void NovaTuneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void NovaTuneProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
// Groups: instances assigned to the same group share their tuning parameters.
void NovaTuneProcessor::timerCallback() { syncGroups(); }

void NovaTuneProcessor::syncGroups()
{
    const int g = (int) real (nt::ids::group);
    if (g != lastGroup)
    {
        lastGroup = g;
        lastApplied.clear();            // (re)join
        seenVersion = 0;
    }
    if (g <= 0) return;

    const auto& ids = syncedIds();
    std::vector<float> cur (ids.size());
    for (size_t i = 0; i < ids.size(); ++i) cur[i] = real (ids[i]);

    auto& gm = nt::GroupManager::get();

    if (lastApplied.empty())
    {
        if (gm.hasData (g))
        {
            std::vector<float> v;
            seenVersion = gm.pull (g, v);
            if (v.size() == ids.size())
                for (size_t i = 0; i < ids.size(); ++i)
                    if (std::abs (v[i] - cur[i]) > 1.0e-4f) setReal (ids[i], v[i]);
            lastApplied = v.size() == ids.size() ? v : cur;
        }
        else
        {
            seenVersion = gm.push (g, cur);
            lastApplied = cur;
        }
        return;
    }

    bool localChange = false;
    for (size_t i = 0; i < ids.size(); ++i)
        if (std::abs (cur[i] - lastApplied[i]) > 1.0e-4f) { localChange = true; break; }

    if (localChange)
    {
        seenVersion = gm.push (g, cur);
        lastApplied = cur;
    }
    else if (gm.version (g) != seenVersion)
    {
        std::vector<float> v;
        seenVersion = gm.pull (g, v);
        if (v.size() == ids.size())
        {
            for (size_t i = 0; i < ids.size(); ++i)
                if (std::abs (v[i] - cur[i]) > 1.0e-4f) setReal (ids[i], v[i]);
            lastApplied = v;
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NovaTuneProcessor(); }
