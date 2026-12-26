#include "FlowLayer.h"

namespace ssv4::gui {

FlowLayer::Path FlowLayer::make(const std::vector<juce::Point<float>>& points) {
    Path p;
    p.path.startNewSubPath(points.front());
    for (size_t i = 1; i < points.size(); ++i) p.path.lineTo(points[i]);
    p.path = p.path.createPathWithRoundedCorners(5.0f);
    juce::PathFlatteningIterator i(p.path);
    float left = 0; // to the next stored point
    while (i.next()) {
        const juce::Point<float> from(i.x1, i.y1), to(i.x2, i.y2);
        const float length = from.getDistanceFrom(to);
        for (; left <= length && length > 0; left += kStep) p.along.push_back(from + (to - from) * (left / length));
        left -= length;
    }
    for (size_t k = 1; k < points.size(); ++k) p.area.push_back(juce::Rectangle<float>(points[k - 1], points[k]).expanded(6.0f).getSmallestIntegerContainer());
    return p;
}

juce::Path FlowLayer::trace(const std::vector<juce::Point<float>>& along, size_t from, size_t to) {
    juce::Path p;
    p.startNewSubPath(along[from]);
    for (size_t i = from + 1; i < to; ++i) {
        const auto in = along[i] - along[i - 1], out = along[i + 1] - along[i];
        if (std::abs(in.x * out.y - in.y * out.x) > 0.01f) p.lineTo(along[i]); // only where it turns
    }
    p.lineTo(along[to]);
    return p;
}

void FlowLayer::setWire(Wire w, std::vector<juce::Point<float>> points) { wires_[(size_t) w] = make(points); }

void FlowLayer::setBranches(std::vector<Branch> branches) {
    branches_.clear();
    for (auto& b : branches) branches_.push_back({make(b.points), std::move(b.params), b.random});
    for (size_t i = 0; i < branches_.size(); ++i) {
        auto& p = branches_[i].path;
        for (size_t k = 0; k < i; ++k) {
            const auto& other = branches_[k];
            if (!other.random || !branches_[i].random) continue; // the model's branches differ in brightness
            size_t n = 0;
            while (n + 1 < std::min(p.along.size(), other.path.along.size()) && p.along[n].getDistanceFrom(other.path.along[n]) < 0.5f) ++n;
            p.shared = std::max(p.shared, n);
        }
        if (p.shared > 0) p.path = trace(p.along, --p.shared, p.along.size() - 1);
    }
    branchLevels_.assign(branches_.size(), 0.0f);
}

void FlowLayer::update(const Frame& f, const NeuralFlow& flow, const RandomPatch& random, double seconds) {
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

    for (size_t i = 0; i < goal.size(); ++i) {
        const float next = goal[i] > levels_[i] ? goal[i] : levels_[i] + 0.15f * (goal[i] - levels_[i]);
        const float value = next < 0.01f ? 0.0f : next;
        if (!juce::exactlyEqual(value, levels_[i]) || value > 0) repaintStrips(wires_[i]);
        levels_[i] = value;
    }
    const auto status = flow.status();
    neural_ = status == NeuralFlow::Status::listening || status == NeuralFlow::Status::deciding ? 1.0f : status == NeuralFlow::Status::done ? 0.5f : 0.0f;
    random_ = 0;
    reach_ = kRandomSpeed * (float) random.elapsed();
    for (int i = 0; i < kNumPatchParams; ++i) random_ = std::max(random_, random.signal((P) i));
    for (size_t i = 0; i < branches_.size(); ++i) {
        const auto& b = branches_[i];
        float value = b.random ? random_ : 0.0f; // the Random cable goes out as a whole, when the last knob has arrived
        if (!b.random) for (auto id : b.params) value = std::max(value, neural_ * flow.confidence(id));
        if (!juce::exactlyEqual(value, branchLevels_[i]) || value > 0) repaintStrips(b.path);
        branchLevels_[i] = value;
    }
    travel_ = (float) std::fmod(seconds * 46.0, 22.0);
    randomTravel_ = (float) std::fmod(seconds * 260.0, 22.0);
}

double FlowLayer::arrival(ParamId id) const {
    for (const auto& b : branches_)
        if (b.random && std::find(b.params.begin(), b.params.end(), id) != b.params.end()) return b.path.length() / kRandomSpeed;
    return 0;
}

// Only the strips: repainting the whole layer would redraw every module on top of it as well.
void FlowLayer::repaintStrips(const Path& p) { for (const auto& r : p.area) repaint(r); }

void FlowLayer::drawFlow(juce::Graphics& g, const Path& p, juce::Colour c, float level, bool arrow, float travel, float reach) const {
    if (p.along.size() < 4) return;
    const float end = p.length();
    const bool under = level > 0 && reach < end; // the signal is still on its way: dark cable ahead of it
    g.setColour(colour::background.interpolatedWith(c, 0.28f + (under ? 0.0f : 0.42f * level)));
    g.strokePath(p.path, juce::PathStrokeType(1.6f));
    if (under) {
        const auto head = (size_t) (reach / kStep);
        if (head <= p.shared + 1) return;
        g.setColour(colour::background.interpolatedWith(c, 0.28f + 0.42f * level));
        g.strokePath(trace(p.along, p.shared, head), juce::PathStrokeType(1.6f));
        g.setColour(c);
        g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre(p.at(reach)));
    }
    if (level > 0) {
        g.setColour(c.withAlpha(0.35f + 0.65f * level));
        for (float d = travel; d < std::min(end, reach); d += 22.0f) if (d >= kStep * (float) p.shared) g.fillEllipse(juce::Rectangle<float>(3.6f, 3.6f).withCentre(p.at(d)));
    }
    if (!arrow) return;
    const auto tip = p.at(end), before = p.at(end - 5.0f);
    juce::Path head;
    head.addArrow({before, tip}, 0.0f, 8.0f, 5.0f);
    g.setColour(colour::background.interpolatedWith(c, 0.45f + 0.55f * level));
    g.fillPath(head);
}

void FlowLayer::paint(juce::Graphics& g) {
    for (const bool busy : {false, true}) // busy ones last, because branches share their first stretch
        for (size_t i = 0; i < branches_.size(); ++i)
            if ((branchLevels_[i] > 0) == busy) drawFlow(g, branches_[i].path, colour::neural, branchLevels_[i], false, branches_[i].random ? randomTravel_ : travel_, branches_[i].random ? reach_ : 1e9f);
    for (size_t i = 0; i < wires_.size(); ++i) drawFlow(g, wires_[i], colour::signal, levels_[i], i >= toFilter, travel_);
}

} // namespace ssv4::gui
