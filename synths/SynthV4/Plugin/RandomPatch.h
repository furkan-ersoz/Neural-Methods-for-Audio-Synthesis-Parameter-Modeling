#pragma once
#include "Characters.h"
#include "PresetManager.h"

namespace ssv4 {

// The Random module's work: fills every patch parameter with values of the chosen character. Message thread only.
class RandomPatch {
public:
    RandomPatch(juce::AudioProcessorValueTreeState& state, PresetManager& presets)
        : state_(state), presets_(presets), rng_((std::uint64_t) juce::Random::getSystemRandom().nextInt64()) {}

    Character character() const { // saved with the project
        const auto id = state_.state.getProperty("randomCharacter").toString();
        for (int i = 0; i < kNumCharacters; ++i) if (id == kCharacters[i].id) return (Character) i;
        return Character::random;
    }
    void setCharacter(Character c) { state_.state.setProperty("randomCharacter", kCharacters[(int) c].id, nullptr); }

    void roll() {
        const auto c = character();
        presets_.show(juce::String("Random: ") + kCharacters[(int) c].name, randomiser_.make(c, rng_));
        ++rolls_;
    }
    int rolls() const { return rolls_; }

private:
    juce::AudioProcessorValueTreeState& state_;
    PresetManager& presets_;
    Rng rng_;
    Randomiser randomiser_;
    int rolls_ = 0;
};

} // namespace ssv4
