#include "FlowLayer.h"

namespace ssv4::gui {

FlowLayer::Path FlowLayer::make(const std::vector<juce::Point<float>>& points) {
    Path p;
    p.path.startNewSubPath(points.front());
    for (size_t i = 1; i < points.size(); ++i) p.path.lineTo(points[i]);
    p.path = p.path.createPathWithRoundedCorners(5.0f);
    p.length = p.path.getLength();
    return p;
}

void FlowLayer::setWire(Wire w, std::vector<juce::Point<float>> points) { wires_[(size_t) w] = make(points); }

void FlowLayer::setBranches(std::vector<Branch> branches) {
    branches_.clear();
    for (auto& b : branches) branches_.push_back({make(b.points), std::move(b.params), b.random});
    branchLevels_.assign(branches_.size(), 0.0f);
}

void FlowLayer::update(const Frame& f, const NeuralFlow& flow, float random, double seconds) {
    using P = ParamId;
    const auto bright = [](float peak) { return peak < 1e-3f ? 0.0f : juce::jlimit(0.0f, 1.0f, (20.0f * std::log10(peak) + 60.0f) / 54.0f); };
    const auto source = [&](P id) { return f.live != nullptr && f.live->voice.env1 > 1e-3f && f[id] > info(id).min ? bright(ParamCodec::toGain(id, f[id])) : 0.0f; };
    std::array<float, numWires> goal{};
    goal[fromA] = source(P::osc_a_level);
    goal[fromB] = source(P::osc_b_level);
    goal[fromNoise] = source(P::noise_level);
    goal[toFilter] = std::max({goal[fromA], goal[fromB], goal[fromNoise]});
    const float voices = bright(2.0f * f.meters->voicePeak), echoes = bright(2.0f * f.meters->delayPeak);
    goal[toAmp] = goal[toFilter];
    goal[toDelay] = voices;
    goal[toReverb] = std::max(voices, echoes);
    goal[toOutput] = bright(2.0f * f.meters->outputPeak);

    bool dirty = false;
    for (size_t i = 0; i < goal.size(); ++i) {
        const float next = goal[i] > levels_[i] ? goal[i] : levels_[i] + 0.15f * (goal[i] - levels_[i]);
        const float value = next < 0.01f ? 0.0f : next;
        dirty |= !juce::exactlyEqual(value, levels_[i]) || value > 0;
        levels_[i] = value;
    }
    const auto status = flow.status();
    neural_ = status == NeuralFlow::Status::listening || status == NeuralFlow::Status::deciding ? 1.0f : status == NeuralFlow::Status::done ? 0.5f : 0.0f;
    random_ = random;
    for (size_t i = 0; i < branches_.size(); ++i) {
        float decided = 0;
        for (auto id : branches_[i].params) decided = std::max(decided, flow.confidence(id));
        const float value = branches_[i].random ? random_ : neural_ * decided;
        dirty |= !juce::exactlyEqual(value, branchLevels_[i]) || value > 0;
        branchLevels_[i] = value;
    }
    if (!dirty) return;
    travel_ = (float) std::fmod(seconds * 46.0, 22.0);
    repaint();
}

void FlowLayer::drawFlow(juce::Graphics& g, const Path& p, juce::Colour c, float level, bool arrow) const {
    if (p.length <= 0) return;
    g.setColour(colour::background.interpolatedWith(c, 0.28f + 0.42f * level));
    g.strokePath(p.path, juce::PathStrokeType(1.6f));
    if (level > 0) {
        g.setColour(c.withAlpha(0.35f + 0.65f * level));
        for (float d = travel_; d < p.length; d += 22.0f) g.fillEllipse(juce::Rectangle<float>(3.6f, 3.6f).withCentre(p.path.getPointAlongPath(d)));
    }
    if (!arrow) return;
    const auto tip = p.path.getPointAlongPath(p.length), before = p.path.getPointAlongPath(p.length - 5.0f);
    juce::Path head;
    head.addArrow({before, tip}, 0.0f, 8.0f, 5.0f);
    g.setColour(colour::background.interpolatedWith(c, 0.45f + 0.55f * level));
    g.fillPath(head);
}

void FlowLayer::paint(juce::Graphics& g) {
    for (const bool busy : {false, true}) // busy ones last, because branches share their first stretch
        for (size_t i = 0; i < branches_.size(); ++i)
            if ((branchLevels_[i] > 0) == busy) drawFlow(g, branches_[i].path, colour::neural, branchLevels_[i], false);
    for (size_t i = 0; i < wires_.size(); ++i) drawFlow(g, wires_[i], colour::signal, levels_[i], i >= toFilter);
}

} // namespace ssv4::gui
