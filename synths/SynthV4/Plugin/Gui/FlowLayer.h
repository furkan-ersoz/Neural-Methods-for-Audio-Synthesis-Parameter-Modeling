#pragma once
#include "Displays.h"

namespace ssv4::gui {

// The two flows, drawn in the gaps between the modules. Amber is audio, with the brightness of the real level at that
// point; blue carries new knob values, from the model, a preset or the Random module, and stays dark while none are on their way.
// The model's cables also move while it is working.
// Where a cable meets a module there is a jack, drawn by JackLayer because it sits on the module's edge.
class FlowLayer final : public juce::Component {
public:
    enum Wire { fromA, fromB, fromNoise, toFilter, toAmp, toDelay, toReverb, toOutput, numWires };

    void setWire(Wire, std::vector<juce::Point<float>>);
    struct Branch { std::vector<juce::Point<float>> points; std::vector<ParamId> params; PatchGlide::Source source; };
    void setBranches(std::vector<Branch>);

    void update(const Frame&, const NeuralFlow&, const PatchGlide&, double seconds);
    double arrival(PatchGlide::Source, ParamId) const; // seconds a value needs to its module
    float level(Wire w) const { return levels_[(size_t) w]; }
    float neuralLevel() const { return neural_; }
    float glideLevel(PatchGlide::Source s) const { return glide_[(size_t) s]; }
    int numJacks() const { return (int) jacks_.size(); }

    void paint(juce::Graphics&) override;
    void paintJacks(juce::Graphics&) const;

private:
    struct Path {
        juce::Path path; // without the stretch that an earlier branch already draws
        size_t shared = 0;
        std::vector<juce::Point<float>> along; // every kStep
        std::vector<juce::Rectangle<int>> area; // the strips it covers
        float length() const { return kStep * (float) (along.size() - 1); }
        juce::Point<float> at(float distance) const { return along[std::min((size_t) (distance / kStep), along.size() - 1)]; }
    };
    static constexpr float kStep = 2.0f, kSpeed = 4500.0f; // pixels, pixels per second
    static Path make(const std::vector<juce::Point<float>>&);
    static juce::Path trace(const std::vector<juce::Point<float>>&, size_t from, size_t to);
    void drawFlow(juce::Graphics&, const Path&, juce::Colour, float level, float travel, float reach = 1e9f) const;
    void repaintStrips(const Path&);

    std::array<Path, numWires> wires_;
    std::array<float, numWires> levels_{};
    struct Route { Path path; std::vector<ParamId> params; PatchGlide::Source source; };
    float reach(const Route& r) const { return glide_[(size_t) r.source] > 0 ? reach_ : 1e9f; } // how far the signal has come
    std::vector<Route> branches_;
    struct Plug { bool wire; size_t index; bool end; }; // one end of one cable
    struct Jack { juce::Point<float> at; juce::Colour colour; std::vector<Plug> plugs; };
    void addJack(juce::Point<float>, juce::Colour, Plug);
    float brightness(const Plug&) const;
    std::vector<Jack> jacks_;
    std::vector<float> branchLevels_;
    std::array<float, PatchGlide::kNumSources> glide_{};
    float neural_ = 0, travel_ = 0, glideTravel_ = 0, reach_ = 0;
};

class JackLayer final : public juce::Component {
public:
    explicit JackLayer(const FlowLayer& f) : flow_(f) { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics& g) override { flow_.paintJacks(g); }

private:
    const FlowLayer& flow_;
};

} // namespace ssv4::gui
