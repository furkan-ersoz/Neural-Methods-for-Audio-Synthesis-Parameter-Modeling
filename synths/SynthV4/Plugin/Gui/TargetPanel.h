#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

namespace ssv4::gui {

// The sound to match, and what the model makes of it. Drop a file or click to choose one.
class TargetPanel final : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient, private juce::ChangeListener {
public:
    explicit TargetPanel(PluginProcessor&);
    ~TargetPanel() override;

    void update(); // every frame
    static juce::String statusText(const NeuralFlow&);
    juce::String resultText() const; // the last line: what was found, or why nothing was

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { hover_ = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { hover_ = false; repaint(); }
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void browse();

    TargetSound& target_;
    PatchMatch& match_;
    const NeuralFlow& flow_;
    int version_ = -1;
    juce::TextButton clear_{"Clear"}, again_{"Try again"};
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::Rectangle<int> screen_;
    bool hover_ = false;
};

} // namespace ssv4::gui
