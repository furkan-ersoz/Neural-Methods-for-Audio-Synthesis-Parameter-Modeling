#include "Knob.h"

namespace ssv4::gui {

namespace {
constexpr float kStart = juce::MathConstants<float>::pi * 1.25f, kEnd = juce::MathConstants<float>::pi * 2.75f;
float angle(float norm) { return kStart + norm * (kEnd - kStart); }
}

Knob::Knob(PluginProcessor& p, ParamId id, const juce::String& label, juce::Colour c)
    : random_(p.random()), parameter_(p.parameter(id)), id_(id), label_(label), colour_(c), attachment_(parameter_, dial_) {
    dial_.setComponentID(info(id).id);
    dial_.setTitle(info(id).name);
    dial_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    dial_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    dial_.setRotaryParameters(kStart, kEnd, true);
    dial_.setMouseDragSensitivity(180);
    dial_.setDoubleClickReturnValue(true, info(id).def);
    dial_.setTooltip(juce::String(info(id).name) + ". Drag to change, hold Cmd for fine steps, double-click for the default.");
    dial_.onValueChange = [this] { showValue(); };
    addAndMakeVisible(dial_);

    value_.setFont(font(11.5f));
    value_.setJustificationType(juce::Justification::centred);
    value_.setBorderSize({});
    value_.setMinimumHorizontalScale(1.0f);
    value_.setEditable(true, false, false);
    value_.onEditorShow = [this] { if (auto* e = value_.getCurrentTextEditor()) e->setJustification(juce::Justification::centred); };
    value_.onTextChange = [this] {
        if (value_.getText().containsAnyOf("0123456789") || value_.getText().containsIgnoreCase("inf") || value_.getText().containsIgnoreCase("off"))
            dial_.setValue(ParamCodec::fromText(id_, value_.getText().toRawUTF8()), juce::sendNotificationSync);
        showValue();
    };
    addAndMakeVisible(value_);
    attachment_.sendInitialUpdate();
    showValue();
}

void Knob::showValue() {
    char text[32];
    ParamCodec::toText(id_, (float) dial_.getValue(), text, sizeof text);
    value_.setText(text, juce::dontSendNotification);
    dial_.repaint();
}

void Knob::setLive(std::optional<float> norm) {
    if (norm.has_value() == live_.has_value() && (!norm || std::abs(*norm - *live_) < 0.002f)) return;
    live_ = norm;
    dial_.repaint();
}

void Knob::setNeural(float confidence) {
    if (juce::exactlyEqual(confidence, neural_)) return;
    neural_ = confidence;
    dial_.repaint();
}

void Knob::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(13);
    value_.setBounds(r.removeFromBottom(15));
    const int size = std::min(r.getWidth(), r.getHeight());
    dial_.setBounds(r.withSizeKeepingCentre(size, size));
}

void Knob::paint(juce::Graphics& g) {
    g.setColour(colour::dim);
    g.setFont(font(11.0f));
    g.drawText(label_, getLocalBounds().removeFromTop(13), juce::Justification::centred, false);
}

void Knob::Dial::paint(juce::Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(3.0f);
    const auto centre = r.getCentre();
    const float radius = std::min(r.getWidth(), r.getHeight()) * 0.5f - 1.5f;
    const auto arc = [&](float from, float to, juce::Colour c, float width, float at) {
        juce::Path p;
        p.addCentredArc(centre.x, centre.y, at, at, 0.0f, angle(std::min(from, to)), angle(std::max(from, to)), true);
        g.setColour(c);
        g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    const float norm = (float) valueToProportionOfLength(getValue());
    const float zero = info(knob.id_).min < 0.0f && !info(knob.id_).offAtMin ? 0.5f : 0.0f;
    const bool over = isMouseOverOrDragging();

    arc(0.0f, 1.0f, colour::track, 3.0f, radius);
    if (std::abs(norm - zero) > 0.002f) arc(zero, norm, knob.colour_.withMultipliedBrightness(over ? 1.12f : 1.0f), 3.0f, radius);
    g.setColour(over ? juce::Colour(0xff2a3039) : juce::Colour(0xff20252c));
    g.fillEllipse(juce::Rectangle<float>(2.0f * (radius - 4.5f), 2.0f * (radius - 4.5f)).withCentre(centre));
    const auto tip = centre.getPointOnCircumference(radius - 6.5f, angle(norm)), root = centre.getPointOnCircumference(radius * 0.35f, angle(norm));
    g.setColour(colour::text);
    g.drawLine({root, tip}, 2.0f);
    if (knob.live_) {
        arc(norm, *knob.live_, juce::Colours::white.withAlpha(0.35f), 1.5f, radius);
        g.setColour(juce::Colours::white);
        g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(centre.getPointOnCircumference(radius, angle(*knob.live_))));
    }
    if (knob.neural_ >= 0.0f) {
        g.setColour(colour::neural.withAlpha(0.2f + 0.8f * knob.neural_));
        g.drawEllipse(r.reduced(-1.5f), 1.3f);
    }
}

void Knob::Dial::mouseDown(const juce::MouseEvent& e) {
    knob.random_.release(knob.id_);
    if (!e.mods.isPopupMenu()) { juce::Slider::mouseDown(e); return; }
    if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto* host = editor->getHostContext())
            if (const auto menu = host->getContextMenuForParameter(&knob.parameter_)) {
                menu->showNativeMenu(editor->getLocalPoint(this, e.getPosition()));
                return;
            }
    juce::PopupMenu menu;
    menu.addItem("Reset to default", [safe = juce::Component::SafePointer<Dial>(this)] { if (safe) safe->setValue(info(safe->knob.id_).def, juce::sendNotificationSync); });
    menu.addItem("Type a value", [safe = juce::Component::SafePointer<Dial>(this)] { if (safe) safe->knob.value_.showEditor(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
}

Choice::Choice(PluginProcessor& p, ParamId id) {
    setComponentID(info(id).id);
    setTitle(info(id).name);
    setTooltip(info(id).name);
    for (int i = 0; i < info(id).numChoices; ++i) addItem(info(id).choices[i], i + 1);
    attachment_ = std::make_unique<juce::ComboBoxParameterAttachment>(p.parameter(id), *this);
}

} // namespace ssv4::gui
