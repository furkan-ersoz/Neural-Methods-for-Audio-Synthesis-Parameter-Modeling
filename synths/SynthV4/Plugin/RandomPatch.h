#pragma once
#include "PatchGlide.h"
#include "PresetManager.h"

namespace ssv4 {

// The Random module's work. A press returns at once: the patch is drawn and listened to in the background while the signal
// is already on its way. Only a patch that passed goes to the knobs; if none did, the old one stays. Message thread only.
class RandomPatch final : private juce::AsyncUpdater {
public:
    RandomPatch(juce::AudioProcessorValueTreeState&, PatchGlide&, PresetManager&);
    ~RandomPatch() override;

    Character character() const; // saved with the project
    void setCharacter(Character);
    void roll(std::optional<std::uint64_t> seed = {}, double silent = Randomiser::kSilent); // the tests choose both

private:
    struct Result { int ticket; Character character; std::optional<Patch> patch; };
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState& state_;
    PatchGlide& glide_;
    PresetManager& presets_;
    Rng rng_; // these two belong to the background thread
    Randomiser randomiser_;
    juce::CriticalSection lock_;
    std::optional<Result> result_;
    juce::ThreadPool pool_{juce::ThreadPoolOptions{}.withThreadName("Random patch").withNumberOfThreads(1)};
};

} // namespace ssv4
