#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ssv4::gui {

namespace colour {
inline const juce::Colour background{0xff0d0f12}, panel{0xff15181d}, screen{0xff0f1115}, edge{0xff242a32}, track{0xff2b323b};
inline const juce::Colour text{0xffdde1e7}, dim{0xff8b95a3}, faint{0xff57606c};
inline const juce::Colour signal{0xfff2a93b}, neural{0xff4da3ff}; // audio, and values on their way to the knobs; nothing else uses these colours
inline const juce::Colour oscA{0xff5ec8b0}, oscB{0xff93cf6b}, noise{0xffb3bac6}, filter{0xffe57f8f};
inline const juce::Colour env1{0xffc99bf2}, env2{0xffa593f7}, lfo1{0xffee8fc6}, lfo2{0xffd07fc0}, effect{0xffbfca72};
}

juce::Font font(float size, bool bold = false);
float textWidth(const juce::Font&, const juce::String&);

class Theme final : public juce::LookAndFeel_V4 {
public:
    Theme();
    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(11.5f); }
    juce::Font getPopupMenuFont() override { return font(13.0f); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return font(12.0f); }
    void drawPopupMenuBackground(juce::Graphics&, int, int) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

} // namespace ssv4::gui
