#pragma once
#include "../NeuralFlow.h"
#include "../PatchGlide.h"
#include "../PresetManager.h"
#include "../TargetSound.h"
#include "PatchModel.h"

namespace ssv4 {

// Finds the patch for the target sound. A new target starts a search in the background; only the chosen patch goes to the
// knobs. A new target, a closed window, or a preset, Random patch or project loaded meanwhile ends it. Message thread only.
class PatchMatch final : private juce::AsyncUpdater, private juce::ChangeListener {
public:
    struct Result { int note = 0; double took = 0, skipped = 0; PatchModel::Found found; };

    PatchMatch(TargetSound&, PatchGlide&, PresetManager&, NeuralFlow&, const juce::File& modelFolder);
    ~PatchMatch() override;

    void setWatched(bool);  // searches only run while the window is open
    void again();           // the same sound with new noise
    void cancel();
    void update();          // every frame: gives way to other patches
    bool canTryAgain() const;
    const std::optional<Result>& result() const { return result_; } // of the patch that is on the knobs
    const juce::String& problem() const { return problem_; }        // of the last search

private:
    struct News { int ticket = 0; PatchModel::Stage stage{}; int step = 0; std::optional<Result> result; juce::String problem, noModel; };
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void handleAsyncUpdate() override;
    void start();
    void tell(News);
    void apply(Result);

    TargetSound& target_;
    PatchGlide& glide_;
    PresetManager& presets_;
    NeuralFlow& flow_;
    PatchModel::Spec spec_;
    bool usable_ = false, watched_ = false;
    std::shared_ptr<const TargetSound::Data> seen_;
    std::optional<Result> result_;
    juce::String problem_;
    int ticket_ = 0, patches_ = 0;
    std::shared_ptr<std::atomic<bool>> stop_;
    juce::CriticalSection lock_;
    std::optional<News> news_;
    std::shared_ptr<PatchModel> model_; // belongs to the background thread
    juce::ThreadPool pool_{juce::ThreadPoolOptions{}.withThreadName("Patch search").withNumberOfThreads(1).withThreadStackSizeBytes(8 << 20)};
};

} // namespace ssv4
