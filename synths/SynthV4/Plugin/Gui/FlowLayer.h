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

    void update(const Frame&, const NeuralFlow&, const RandomPatch&, double seconds);
    double arrival(ParamId) const; // seconds a random value needs to its module
    float level(Wire w) const { return levels_[(size_t) w]; }
    float neuralLevel() const { return neural_; }
    float randomLevel() const { return random_; }

    void paint(juce::Graphics&) override;

private:
    struct Path {
        juce::Path path; // without the stretch that an earlier branch already draws
        size_t shared = 0;
        std::vector<juce::Point<float>> along; // every kStep
        std::vector<juce::Rectangle<int>> area; // the strips it covers
        float length() const { return kStep * (float) (along.size() - 1); }
        juce::Point<float> at(float distance) const { return along[std::min((size_t) (distance / kStep), along.size() - 1)]; }
    };
    static constexpr float kStep = 2.0f, kRandomSpeed = 4500.0f; // pixels, pixels per second
    static Path make(const std::vector<juce::Point<float>>&);
    static juce::Path trace(const std::vector<juce::Point<float>>&, size_t from, size_t to);
    void drawFlow(juce::Graphics&, const Path&, juce::Colour, float level, bool arrow, float travel, float reach = 1e9f) const;
    void repaintStrips(const Path&);

    std::array<Path, numWires> wires_;
    std::array<float, numWires> levels_{};
    struct Route { Path path; std::vector<ParamId> params; bool random; };
    std::vector<Route> branches_;
    std::vector<float> branchLevels_;
    float neural_ = 0, random_ = 0, travel_ = 0, randomTravel_ = 0, reach_ = 0;
};

} // namespace ssv4::gui
