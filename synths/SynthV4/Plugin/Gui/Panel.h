#pragma once
#include "Displays.h"
#include "Knob.h"

namespace ssv4::gui {

struct KnobSpec { ParamId id; const char* label; };

// A module: title and menus on top, its live screen, then its knobs.
class Panel final : public juce::Component {
public:
    Panel(PluginProcessor&, const juce::String& title, juce::Colour, std::vector<ParamId> choices, std::vector<KnobSpec> knobs, std::unique_ptr<Display>);

    void update(const Frame&, const NeuralFlow&, float arriving = 0); // arriving: random values reach the knobs, 0..1
    Knob* knob(ParamId);

    void paint(juce::Graphics&) override;
    void resized() override;

    static void paintBox(juce::Graphics&, juce::Component&, const juce::String& title, juce::Colour);
    static constexpr int kTitle = 28;

private:
    juce::String title_;
    juce::Colour colour_;
    std::unique_ptr<Display> display_;
    std::vector<std::unique_ptr<Choice>> choices_;
    std::vector<std::pair<ParamId, std::unique_ptr<Knob>>> knobs_;
    std::vector<ParamId> choiceIds_;
    int neuralVersion_ = -1;
    float arriving_ = 0;
};

} // namespace ssv4::gui
