#include "RandomPanel.h"
#include "Panel.h"

namespace ssv4::gui {

RandomPanel::RandomPanel(PluginProcessor& p) : random_(p.random()) {
    setOpaque(true);
    setComponentID("random");
    setTitle("Random");
    setTooltip("One column per parameter: the range this character draws from, and the knob's place in it");
    character_.setComponentID("random_character");
    character_.setTitle("Character");
    for (int i = 0; i < kNumCharacters; ++i) character_.addItem(kCharacters[i].name, i + 1);
    character_.onChange = [this] { random_.setCharacter((Character) character_.getSelectedItemIndex()); };
    roll_.setComponentID("random_roll");
    roll_.setTooltip("Fill every knob except the output module's");
    roll_.setWantsKeyboardFocus(false);
    roll_.onClick = [this] { random_.roll(); };
    addAndMakeVisible(character_);
    addAndMakeVisible(roll_);
}

void RandomPanel::measure(Character c) {
    for (size_t i = 0; i < ranges_.size(); ++i) ranges_[i] = {1.0f, 0.0f};
    for (const auto& g : groups(c))
        for (const auto& r : g.rules) {
            auto& range = ranges_[(size_t) r.id];
            const auto add = [&range, id = r.id](float v) { const float n = ParamCodec::toNorm(id, v); range = {std::min(range.first, n), std::max(range.second, n)}; };
            if (r.choices.empty()) { add(r.low); add(r.high); }
            for (const auto& choice : r.choices) add(choice.first);
        }
}

void RandomPanel::update(const Frame& f) {
    const int c = (int) random_.character();
    bool dirty = false;
    if (c != shown_) {
        shown_ = c;
        measure((Character) c);
        character_.setSelectedItemIndex(c, juce::dontSendNotification);
        character_.setTooltip(kCharacters[c].tip);
        dirty = true;
    }
    for (size_t i = 0; i < knobs_.size(); ++i) {
        const float n = ParamCodec::toNorm((ParamId) i, f.values[i]);
        dirty |= std::abs(n - knobs_[i]) > 1e-3f;
        knobs_[i] = n;
    }
    if (dirty) repaint(screen_);
}

void RandomPanel::resized() {
    auto r = getLocalBounds().reduced(8, 0).withTrimmedTop(Panel::kTitle + 4).withTrimmedBottom(8);
    roll_.setBounds(r.removeFromBottom(26));
    r.removeFromBottom(6);
    character_.setBounds(r.removeFromBottom(22));
    r.removeFromBottom(6);
    screen_ = r;
}

void RandomPanel::paint(juce::Graphics& g) {
    Panel::paintBox(g, *this, "RANDOM", colour::neural);
    g.setColour(colour::screen);
    g.fillRoundedRectangle(screen_.toFloat(), 3.0f);
    const auto r = screen_.toFloat().reduced(5.0f, 6.0f);
    const float step = r.getWidth() / (float) kNumPatchParams;
    const auto y = [&](float norm) { return r.getBottom() - norm * r.getHeight(); };
    for (size_t i = 0; i < knobs_.size(); ++i) {
        const float x = r.getX() + ((float) i + 0.5f) * step;
        if (const auto [low, high] = ranges_[i]; low <= high) {
            g.setColour(colour::neural.withAlpha(0.28f));
            g.fillRect(x - 0.7f, y(high) - 0.7f, 1.4f, y(low) - y(high) + 1.4f);
        }
        g.setColour(colour::text);
        g.fillEllipse(juce::Rectangle<float>(2.6f, 2.6f).withCentre({x, y(knobs_[i])}));
    }
}

} // namespace ssv4::gui
