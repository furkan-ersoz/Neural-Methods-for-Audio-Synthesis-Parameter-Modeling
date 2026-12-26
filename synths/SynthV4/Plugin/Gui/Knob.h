#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"
#include <optional>

namespace ssv4::gui {

// Name, dial and value in real units. Click the value to type one, double-click the dial for the default. A small dot
// shows where modulation has moved the parameter right now.
class Knob final : public juce::Component {
public:
    Knob(PluginProcessor&, ParamId, const juce::String& label, juce::Colour);

    void setLive(std::optional<float> norm);
    void setNeural(float confidence); // -1: none
    juce::Slider& slider() { return dial_; }
    const juce::String& label() const { return label_; }

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Dial final : juce::Slider {
        explicit Dial(Knob& k) : knob(k) {}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        Knob& knob;
    };
    void showValue();

    RandomPatch& random_;
    juce::RangedAudioParameter& parameter_;
    ParamId id_;
    juce::String label_;
    juce::Colour colour_;
    Dial dial_{*this};
    juce::Label value_;
    std::optional<float> live_;
    float neural_ = -1.0f;
    juce::SliderParameterAttachment attachment_;
};

// The menu of a choice parameter.
class Choice final : public juce::ComboBox {
public:
    Choice(PluginProcessor&, ParamId);

private:
    std::unique_ptr<juce::ComboBoxParameterAttachment> attachment_;
};

} // namespace ssv4::gui
