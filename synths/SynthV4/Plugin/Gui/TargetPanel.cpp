#include "TargetPanel.h"
#include "Panel.h"

namespace ssv4::gui {

TargetPanel::TargetPanel(PluginProcessor& p) : target_(p.target()), match_(p.match()), flow_(p.neuralFlow()) {
    setOpaque(true);
    setComponentID("target");
    setTitle("Target sound");
    setTooltip("The sound you want to match");
    clear_.onClick = [this] { target_.clear(); };
    again_.setComponentID("target_again");
    again_.setTooltip("Search for the same sound once more, from another starting point");
    again_.setWantsKeyboardFocus(false);
    again_.onClick = [this] { match_.again(); };
    addChildComponent(clear_);
    addChildComponent(again_);
    target_.addChangeListener(this);
    changeListenerCallback(nullptr);
}

TargetPanel::~TargetPanel() { target_.removeChangeListener(this); }

juce::String TargetPanel::statusText(const NeuralFlow& f) {
    switch (f.status()) {
        case NeuralFlow::Status::noModel: return juce::String(f.reason());
        case NeuralFlow::Status::idle: return "Model ready";
        case NeuralFlow::Status::listening: return "Listening";
        case NeuralFlow::Status::deciding: return "Step " + juce::String(f.step()) + "/" + juce::String(f.count());
        case NeuralFlow::Status::playing: return "Playing " + juce::String(f.count()) + " candidates";
        case NeuralFlow::Status::done: return "Done";
    }
    return {};
}

juce::String TargetPanel::resultText() const {
    if (flow_.status() == NeuralFlow::Status::noModel) return statusText(flow_);
    if (match_.problem().isNotEmpty()) return match_.problem();
    const auto& r = match_.result();
    if (!r) return {};
    return "Play " + juce::MidiMessage::getMidiNoteName(r->note, true, true, 3) + ", " + juce::String(r->found.candidates[r->found.best].db, 1) + " dB in " + juce::String(r->took, 1) + " s";
}

void TargetPanel::update() {
    again_.setVisible(match_.canTryAgain());
    if (std::exchange(version_, flow_.version()) == flow_.version()) return;
    const auto& r = match_.result();
    setTooltip(r ? "The difference to the target in dB, lower is closer. Hold the note for about " + juce::String(r->found.candidates[r->found.best].seconds, 1) + " s to hear it the same way. The brighter a knob's blue ring, the more of the 16 candidates agreed on it." : juce::String("The sound you want to match"));
    repaint();
}

void TargetPanel::changeListenerCallback(juce::ChangeBroadcaster*) {
    clear_.setVisible(target_.data() != nullptr);
    repaint();
}

void TargetPanel::resized() {
    auto r = getLocalBounds().reduced(8, 0);
    clear_.setBounds(r.getRight() - 48, 6, 48, 19);
    again_.setBounds(r.getRight() - 64, getHeight() - 24, 64, 19);
    screen_ = r.withTrimmedTop(Panel::kTitle + 4).withTrimmedBottom(44);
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
    const bool working = flow_.status() != NeuralFlow::Status::noModel;
    const int first = getHeight() - 43, last = getHeight() - 24, wide = getWidth() - 20;
    if (data != nullptr && !target_.loading()) {
        g.setColour(colour::dim);
        const auto note = data->note >= 0 ? juce::MidiMessage::getMidiNoteName(data->note, true, true, 3) + " " + (data->cents < 0 ? "" : "+") + juce::String(juce::roundToInt(data->cents)) + " ct" : juce::String("no clear note");
        g.drawText(data->name, 112, 6, getWidth() - 112 - 64, 19, juce::Justification::centredRight, true);
        g.setColour(colour::text);
        g.drawText(note + ", " + juce::String(data->seconds, 2) + " s" + (data->shortened ? " (first 30 s)" : ""), 10, first, wide - 105, 19, juce::Justification::centredLeft, true);
        if (working) {
            g.setColour(colour::neural);
            g.drawText(statusText(flow_), getWidth() - 115, first, 105, 19, juce::Justification::centredRight, true);
        }
        g.setColour(working ? colour::text : colour::dim);
        g.drawText(resultText(), 10, last, again_.isVisible() ? wide - 68 : wide, 19, juce::Justification::centredLeft, true);
    } else {
        g.setColour(working ? colour::neural : colour::dim);
        g.drawText(statusText(flow_), 10, last - 9, wide, 19, juce::Justification::centred, true);
    }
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
