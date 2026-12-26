#pragma once
#include "../PluginProcessor.h"
#include "Displays.h"

namespace ssv4::gui {

// Fills the patch with random values. The screen has one column per parameter: the range the character draws from, and
// where the knob stands now.
class RandomPanel final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit RandomPanel(PluginProcessor&);

    void update(const Frame&);

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void measure(Character);

    RandomPatch& random_;
    juce::ComboBox character_;
    juce::TextButton roll_{"Randomise"};
    juce::Rectangle<int> screen_;
    int shown_ = -1;
    std::array<std::pair<float, float>, kNumPatchParams> ranges_{}; // knob positions
    std::array<float, kNumPatchParams> knobs_{};
};

} // namespace ssv4::gui
