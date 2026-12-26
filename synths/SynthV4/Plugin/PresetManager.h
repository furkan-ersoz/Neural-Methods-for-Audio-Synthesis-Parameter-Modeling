#pragma once
#include "ParamCodec.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ssv4 {

// Factory presets come from presets/factory.json, user presets are small XML files with real units. Loading one never
// touches the play controls (volume, tune, bend range, velocity). Message thread only.
class PresetManager {
public:
    using Values = std::array<float, kNumPatchParams>; // real units
    struct Entry { juce::String name, category; int factory = -1; juce::File file; };

    PresetManager(juce::AudioProcessorValueTreeState&, juce::File userFolder);

    static juce::File defaultFolder();
    void rescan();
    const std::vector<Entry>& entries() const { return entries_; }
    int current() const { return current_; } // -1: none
    juce::String currentName() const;
    bool modified() const;

    bool load(int index);
    void loadInit();
    void step(int direction);
    void announce(const juce::String& name, const Values&); // a patch that is not in the list; its values are set elsewhere
    std::function<void()> beforeChange;                      // the whole patch is about to be replaced
    juce::Result save(const juce::String& name); // refuses to overwrite a factory name; overwrites a user preset

    void writeTo(juce::ValueTree&) const;
    void readFrom(const juce::ValueTree&);

private:
    static Values defaults();
    Values read() const;
    void apply(const Values&);
    void setCurrent(int index, const juce::String& name);

    juce::AudioProcessorValueTreeState& state_;
    juce::File folder_;
    std::vector<Entry> entries_;
    int current_ = -1;
    juce::String name_ = "Init";
    Values loaded_ = defaults();
};

} // namespace ssv4
