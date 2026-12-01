#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace nt
{
// Process-wide store for linked ("grouped") instances. Only used from the message thread.
class GroupManager
{
public:
    static constexpr int numGroups = 8;

    static GroupManager& get()
    {
        static GroupManager g;
        return g;
    }

    bool hasData (int group) const
    {
        const juce::ScopedLock sl (lock);
        return slots[(size_t) (group - 1)].hasData;
    }

    uint32_t version (int group) const
    {
        const juce::ScopedLock sl (lock);
        return slots[(size_t) (group - 1)].version;
    }

    uint32_t push (int group, const std::vector<float>& values)
    {
        const juce::ScopedLock sl (lock);
        auto& s = slots[(size_t) (group - 1)];
        s.values  = values;
        s.hasData = true;
        return ++s.version;
    }

    uint32_t pull (int group, std::vector<float>& out) const
    {
        const juce::ScopedLock sl (lock);
        const auto& s = slots[(size_t) (group - 1)];
        out = s.values;
        return s.version;
    }

private:
    struct Slot { std::vector<float> values; uint32_t version = 0; bool hasData = false; };
    mutable juce::CriticalSection lock;
    std::array<Slot, numGroups> slots;
};
} // namespace nt
