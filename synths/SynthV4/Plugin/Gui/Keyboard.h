#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace ssv4::gui {

// Plays through a lock-free queue and shows the notes the engine is holding, wherever they came from.
class Keyboard final : public juce::MidiKeyboardComponent {
public:
    Keyboard(PluginProcessor&, juce::MidiKeyboardState&);
    ~Keyboard() override;
    void update(const UiState& state, bool fresh);

    void drawWhiteNote(int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
    void drawBlackNote(int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;

private:
    struct Player final : juce::MidiKeyboardState::Listener {
        explicit Player(PluginProcessor& p) : processor(p) {}
        void handleNoteOn(juce::MidiKeyboardState*, int, int note, float velocity) override { processor.playFromUi(note, velocity); }
        void handleNoteOff(juce::MidiKeyboardState*, int, int note, float) override { processor.playFromUi(note, 0.0f); }
        PluginProcessor& processor;
    };
    bool held(int note) const { return (held_[(size_t) (note >> 5)] >> (note & 31) & 1u) != 0; }

    Player player_;
    juce::MidiKeyboardState& state_;
    std::array<std::uint32_t, 4> held_{};
};

} // namespace ssv4::gui
