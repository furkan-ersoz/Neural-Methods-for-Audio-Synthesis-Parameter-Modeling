#pragma once
#include "FlowLayer.h"
#include "Keyboard.h"
#include "Panel.h"
#include "RandomPanel.h"
#include "TargetPanel.h"

namespace ssv4::gui {

class Editor final : public juce::AudioProcessorEditor {
public:
    static constexpr int kWidth = 1240, kHeight = 760; // the design size; the window scales it as a whole

    explicit Editor(PluginProcessor&);
    ~Editor() override;

    void refresh(double seconds); // one screen frame; the display link calls this while the window is visible

    void paint(juce::Graphics&) override;
    void resized() override;

    FlowLayer& flow() { return flow_; }
    JackLayer& jacks() { return jacks_; }
    juce::Component& content() { return content_; }

private:
    struct Header final : juce::Component {
        explicit Header(Editor&);
        void update(const UiState&, bool playing);
        void paint(juce::Graphics&) override;
        void resized() override;
        void showMenu();
        void askForName();
        Editor& editor;
        juce::TextButton previous{"<"}, preset, next{">"}, save{"Save"};
        juce::String shown;
        int voices = 0;
    };

    void layOut();

    PluginProcessor& processor_;
    Theme theme_;
    juce::Component content_;
    Header header_{*this};
    FlowLayer flow_;
    JackLayer jacks_{flow_};
    Panel oscA_, oscB_, noise_, filter_, lfo1_, lfo2_, env2_, env1_, delay_, reverb_, output_;
    TargetPanel target_;
    RandomPanel random_;
    juce::MidiKeyboardState keyboardState_;
    Keyboard keyboard_;
    juce::TooltipWindow tooltips_{this, 900};
    std::unique_ptr<juce::AlertWindow> dialog_;

    Frame frame_;
    UiState meters_;
    double lastNews_ = -1, lastFrame_ = 0;
    juce::VBlankAttachment vblank_;
};

} // namespace ssv4::gui
