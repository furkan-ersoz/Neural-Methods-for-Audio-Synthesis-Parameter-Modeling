#include "Panel.h"

namespace ssv4::gui {

Panel::Panel(PluginProcessor& p, const juce::String& title, juce::Colour c, std::vector<ParamId> choices, std::vector<KnobSpec> knobs, std::unique_ptr<Display> display)
    : title_(title), colour_(c), display_(std::move(display)), choiceIds_(std::move(choices)) {
    setOpaque(true);
    addAndMakeVisible(*display_);
    for (auto id : choiceIds_) addAndMakeVisible(*choices_.emplace_back(std::make_unique<Choice>(p, id)));
    for (const auto& k : knobs) addAndMakeVisible(*knobs_.emplace_back(k.id, std::make_unique<Knob>(p, k.id, k.label, c)).second);
}

Knob* Panel::knob(ParamId id) {
    for (auto& [other, k] : knobs_) if (other == id) return k.get();
    return nullptr;
}

void Panel::update(const Frame& frame, const NeuralFlow& flow, float arriving) {
    display_->update(frame);
    if (neuralVersion_ == flow.version() && juce::exactlyEqual(arriving_, arriving)) return;
    neuralVersion_ = flow.version();
    arriving_ = arriving;
    for (auto& [id, k] : knobs_) k->setNeural(std::max(flow.confidence(id), arriving > 0 ? arriving : -1.0f));
}

void Panel::paintBox(juce::Graphics& g, juce::Component& c, const juce::String& title, juce::Colour colour) {
    g.fillAll(colour::background);
    const auto r = c.getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(colour::panel);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(colour::edge);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    g.setColour(colour);
    g.fillRect(10.0f, 10.0f, 3.0f, 10.0f);
    g.setColour(colour::text);
    g.setFont(font(12.5f, true));
    g.drawText(title, 18, 0, c.getWidth() - 24, 30, juce::Justification::centredLeft, false);
}

void Panel::paint(juce::Graphics& g) {
    paintBox(g, *this, title_, colour_);
    // "to" in front of a modulation target says what the menu is without another label.
    for (size_t i = 0; i < choices_.size(); ++i)
        if (juce::String(info(choiceIds_[i]).id).endsWith("_target")) {
            g.setColour(colour::dim);
            g.setFont(font(11.0f));
            g.drawText("to", choices_[i]->getX() - 16, choices_[i]->getY(), 13, choices_[i]->getHeight(), juce::Justification::centredRight, false);
        }
}

void Panel::resized() {
    auto r = getLocalBounds().reduced(8, 0);
    auto top = r.removeFromTop(kTitle + 1);
    top = top.withTrimmedTop(6).withHeight(20);
    for (size_t i = choices_.size(); i-- > 0;) {
        const auto id = choiceIds_[i];
        float widest = 0;
        for (int k = 0; k < info(id).numChoices; ++k) widest = std::max(widest, textWidth(font(11.5f), info(id).choices[k]));
        choices_[i]->setBounds(top.removeFromRight((int) std::ceil(widest) + 28));
        top.removeFromRight(juce::String(info(id).id).endsWith("_target") ? 20 : 5);
    }
    r.removeFromTop(3);
    r.removeFromBottom(6);
    auto knobs = r.removeFromBottom(74);
    r.removeFromBottom(5);
    display_->setBounds(r);
    const int n = (int) knobs_.size();
    for (int i = 0; i < n; ++i) knobs_[(size_t) i].second->setBounds(knobs.getX() + knobs.getWidth() * i / n, knobs.getY(), knobs.getWidth() / n, knobs.getHeight());
}

} // namespace ssv4::gui
