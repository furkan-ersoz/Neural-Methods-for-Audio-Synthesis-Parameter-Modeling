#include "RandomPatch.h"

namespace ssv4 {

RandomPatch::RandomPatch(juce::AudioProcessorValueTreeState& state, PatchGlide& glide, PresetManager& presets)
    : state_(state), glide_(glide), presets_(presets), rng_((std::uint64_t) juce::Random::getSystemRandom().nextInt64()) {}

RandomPatch::~RandomPatch() {
    pool_.removeAllJobs(true, 10000);
    cancelPendingUpdate();
}

Character RandomPatch::character() const {
    const auto id = state_.state.getProperty("randomCharacter").toString();
    for (int i = 0; i < kNumCharacters; ++i) if (id == kCharacters[i].id) return (Character) i;
    return Character::random;
}

void RandomPatch::setCharacter(Character c) { state_.state.setProperty("randomCharacter", kCharacters[(int) c].id, nullptr); }

void RandomPatch::roll(std::optional<std::uint64_t> seed, double silent) {
    pool_.removeAllJobs(false, 0); // presses that have not been started yet
    pool_.addJob([this, ticket = glide_.depart(PatchGlide::Source::random), c = character(), seed, silent] {
        const juce::ScopedNoDenormals noDenormals;
        if (seed) rng_ = Rng(*seed);
        const auto patch = randomiser_.make(c, rng_, silent);
        {
            const juce::ScopedLock lock(lock_);
            result_ = Result{ticket, c, patch};
        }
        triggerAsyncUpdate();
    });
}

void RandomPatch::handleAsyncUpdate() {
    std::optional<Result> r;
    {
        const juce::ScopedLock lock(lock_);
        r.swap(result_);
    }
    if (!r) return;
    if (!r->patch) glide_.abandon(r->ticket);
    else if (glide_.go(r->ticket, *r->patch)) presets_.announce(juce::String("Random: ") + kCharacters[(int) r->character].name, *r->patch);
}

} // namespace ssv4
