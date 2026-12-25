#pragma once
#include "Displays.h"

namespace ssv4::gui {

// The two flows, drawn in the gaps between the modules. Amber is audio, with the brightness of the real level at that
// point; blue is the model's work and stays dark while there is none.
class FlowLayer final : public juce::Component {
public:
    enum Wire { fromA, fromB, fromNoise, toFilter, toAmp, toDelay, toReverb, toOutput, numWires };

    void setWire(Wire, std::vector<juce::Point<float>>);
    struct Branch { std::vector<juce::Point<float>> points; std::vector<ParamId> params; };
    void setBranches(std::vector<Branch>);

    void update(const Frame&, const NeuralFlow&, double seconds);
    float level(Wire w) const { return levels_[(size_t) w]; }
    float neuralLevel() const { return neural_; }

    void paint(juce::Graphics&) override;

private:
    struct Path { juce::Path path; float length = 0; };
    static Path make(const std::vector<juce::Point<float>>&);
    void drawFlow(juce::Graphics&, const Path&, juce::Colour, float level, bool arrow) const;

    std::array<Path, numWires> wires_;
    std::array<float, numWires> levels_{};
    std::vector<std::pair<Path, std::vector<ParamId>>> branches_;
    std::vector<float> branchLevels_;
    float neural_ = 0, travel_ = 0;
};

} // namespace ssv4::gui
