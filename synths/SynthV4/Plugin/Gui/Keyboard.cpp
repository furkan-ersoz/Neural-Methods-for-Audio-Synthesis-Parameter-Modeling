#include "Keyboard.h"

namespace ssv4::gui {

Keyboard::Keyboard(PluginProcessor& p, juce::MidiKeyboardState& s) : MidiKeyboardComponent(s, horizontalKeyboard), player_(p), state_(s) {
    setComponentID("keyboard");
    setAvailableRange(21, 108);
    setScrollButtonsVisible(false);
    setOctaveForMiddleC(3);
    setVelocity(0.8f, true);
    // Computer keys only play in the Standalone; inside a DAW they belong to the DAW.
    const bool standalone = p.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
    if (!standalone) clearKeyMappings();
    setWantsKeyboardFocus(standalone);
    state_.addListener(&player_);
}

Keyboard::~Keyboard() {
    state_.allNotesOff(0);
    state_.removeListener(&player_);
}

void Keyboard::update(const UiState& s, bool fresh) {
    const auto held = fresh ? s.held : std::array<std::uint32_t, 4>{};
    if (held == held_) return;
    held_ = held;
    repaint();
}

void Keyboard::drawWhiteNote(int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour) {
    const auto key = r.reduced(0.5f, 0.0f);
    g.setColour(down || held(note) ? colour::signal : over ? juce::Colour(0xffd3d7dd) : juce::Colour(0xffbcc1c9));
    g.fillRect(key);
    if (note % 12 == 0) {
        g.setColour(juce::Colour(0xff4d545e));
        g.setFont(font(9.5f));
        g.drawText(juce::MidiMessage::getMidiNoteName(note, true, true, 3), key.withTrimmedTop(key.getHeight() - 15.0f), juce::Justification::centred, false);
    }
}

void Keyboard::drawBlackNote(int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour) {
    g.setColour(down || held(note) ? colour::signal : over ? juce::Colour(0xff39404a) : juce::Colour(0xff1b1f25));
    g.fillRect(r);
    g.setColour(colour::background);
    g.drawRect(r, 1.0f);
}

} // namespace ssv4::gui
