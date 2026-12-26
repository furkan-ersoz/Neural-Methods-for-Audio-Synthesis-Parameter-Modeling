#pragma once
#include "Displays.h"

namespace ssv4::gui {

// The two flows, drawn in the gaps between the modules. Amber is audio, with the brightness of the real level at that
// point; blue carries new knob values, from the model or from the Random module, and stays dark while none are on their way.
class FlowLayer final : public juce::Component {
public:
    enum Wire { fromA, fromB, fromNoise, toFilter, toAmp, toDelay, toReverb, toOutput, numWires };

    void setWire(Wire, std::vector<juce::Point<float>>);
    struct Branch { std::vector<juce::Point<float>> points; std::vector<ParamId> params; bool random = false; };
    void setBranches(std::vector<Branch>);

    void update(const Frame&, const NeuralFlow&, float random, double seconds); // random: 0..1, values on their way
    float level(Wire w) const { return levels_[(size_t) w]; }
    float neuralLevel() const { return neural_; }
    float randomLevel() const { return random_; }

    void paint(juce::Graphics&) override;

private:
    struct Path { juce::Path path; float length = 0; };
    static Path make(const std::vector<juce::Point<float>>&);
    void drawFlow(juce::Graphics&, const Path&, juce::Colour, float level, bool arrow) const;

    std::array<Path, numWires> wires_;
    std::array<float, numWires> levels_{};
    struct Route { Path path; std::vector<ParamId> params; bool random; };
    std::vector<Route> branches_;
    std::vector<float> branchLevels_;
    float neural_ = 0, random_ = 0, travel_ = 0;
};

} // namespace ssv4::gui
