#include "TargetPanel.h"
#include "Panel.h"

namespace ssv4::gui {

TargetPanel::TargetPanel(PluginProcessor& p) : target_(p.target()) {
    setOpaque(true);
    setComponentID("target");
    setTitle("Target sound");
    setTooltip("The sound you want to match");
    clear_.onClick = [this] { target_.clear(); };
    addChildComponent(clear_);
    target_.addChangeListener(this);
    changeListenerCallback(nullptr);
}

TargetPanel::~TargetPanel() { target_.removeChangeListener(this); }

juce::String TargetPanel::statusText(NeuralFlow::Status s) {
    switch (s) {
        case NeuralFlow::Status::noModel: return "Matching is off: the V4 model is not trained yet";
        case NeuralFlow::Status::idle: return "Model ready";
        case NeuralFlow::Status::listening: return "Listening to the target";
        case NeuralFlow::Status::deciding: return "Setting the knobs";
        case NeuralFlow::Status::done: return "Done";
    }
    return {};
}

void TargetPanel::update(const NeuralFlow& flow) {
    if (status_ == flow.status()) return;
    status_ = flow.status();
    repaint();
}

void TargetPanel::changeListenerCallback(juce::ChangeBroadcaster*) {
    clear_.setVisible(target_.data() != nullptr);
    repaint();
}

void TargetPanel::resized() {
    auto r = getLocalBounds().reduced(8, 0);
    clear_.setBounds(r.getRight() - 48, 6, 48, 19);
    screen_ = r.withTrimmedTop(Panel::kTitle + 4).withTrimmedBottom(26);
}

void TargetPanel::paint(juce::Graphics& g) {
    Panel::paintBox(g, *this, "TARGET SOUND", colour::neural);
    g.setColour(colour::screen);
    g.fillRoundedRectangle(screen_.toFloat(), 3.0f);
    const auto data = target_.data();
    const auto middle = [&](const juce::String& a, const juce::String& b) {
        auto r = screen_.withSizeKeepingCentre(screen_.getWidth() - 12, 36);
        g.setFont(font(13.0f));
        g.setColour(colour::text);
        g.drawText(a, r.removeFromTop(18), juce::Justification::centred, true);
        g.setFont(font(11.0f));
        g.setColour(colour::dim);
        g.drawText(b, r, juce::Justification::centred, true);
    };
    if (target_.loading()) middle("Reading the file", {});
    else if (target_.error().isNotEmpty()) middle(target_.error(), "Try a WAV, AIFF, FLAC or MP3 file");
    else if (data == nullptr) middle("Drop a sound here", "or click to choose. Single notes work best.");
    else {
        auto r = screen_.reduced(4);
        auto wave = r.removeFromTop(r.getHeight() * 2 / 5).toFloat();
        r.removeFromTop(3);
        g.setColour(colour::neural);
        for (int x = 0; x < (int) wave.getWidth(); ++x) {
            const float h = std::max(1.0f, data->peaks[(size_t) (x * 512 / (int) wave.getWidth())] * wave.getHeight());
            g.fillRect(wave.getX() + (float) x, wave.getCentreY() - 0.5f * h, 1.0f, h);
        }
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(data->mel, r.toFloat(), juce::RectanglePlacement::stretchToFit);
    }
    if (hover_) {
        g.setColour(colour::neural);
        g.drawRoundedRectangle(screen_.toFloat().reduced(0.5f), 3.0f, 1.5f);
    }

    g.setFont(font(11.0f));
    if (data != nullptr && !target_.loading()) {
        g.setColour(colour::dim);
        const auto note = data->note >= 0 ? juce::MidiMessage::getMidiNoteName(data->note, true, true, 3) + " " + (data->cents < 0 ? "" : "+") + juce::String(juce::roundToInt(data->cents)) + " ct" : juce::String("no clear note");
        g.drawText(data->name, 112, 6, getWidth() - 112 - 64, 19, juce::Justification::centredRight, true);
        g.setColour(colour::text);
        g.drawText(note + ", " + juce::String(data->seconds, 2) + " s" + (data->shortened ? " (first 30 s)" : ""), 10, getHeight() - 24, 130, 20, juce::Justification::centredLeft, true);
    }
    g.setColour(status_ == NeuralFlow::Status::noModel ? colour::dim : colour::neural);
    const bool alone = data == nullptr;
    g.drawText(alone || status_ != NeuralFlow::Status::noModel ? statusText(status_) : "Model not trained", alone ? 10 : 140, getHeight() - 24, getWidth() - (alone ? 20 : 150), 20, alone ? juce::Justification::centred : juce::Justification::centredRight, true);
}

void TargetPanel::mouseUp(const juce::MouseEvent& e) {
    if (e.mouseWasClicked() && screen_.contains(e.getPosition())) browse();
}

void TargetPanel::browse() {
    chooser_ = std::make_unique<juce::FileChooser>("Choose a sound to match", juce::File(), target_.wildcard());
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& c) { if (c.getResult().existsAsFile()) target_.load(c.getResult()); });
}

bool TargetPanel::isInterestedInFileDrag(const juce::StringArray& files) {
    return files.size() == 1 && target_.wildcard().containsIgnoreCase("*" + juce::File(files[0]).getFileExtension());
}

void TargetPanel::filesDropped(const juce::StringArray& files, int, int) {
    hover_ = false;
    target_.load(juce::File(files[0]));
}

} // namespace ssv4::gui
