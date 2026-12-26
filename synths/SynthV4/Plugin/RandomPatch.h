#pragma once
#include "Characters.h"
#include "PresetManager.h"

namespace ssv4 {

// The Random module's work. A press returns at once: the patch is drawn and listened to in the background while the signal
// travels along the cables, and each knob then glides to its new value when the signal reaches its module. The real
// parameters move, so what is seen is what is heard. Message thread only, except cancel().
class RandomPatch final : private juce::Timer {
public:
    static constexpr double kGlide = 0.55, kFade = 0.3; // seconds

    RandomPatch(juce::AudioProcessorValueTreeState&, PresetManager&);
    ~RandomPatch() override;

    Character character() const; // saved with the project
    void setCharacter(Character);

    void roll();
    void advance(double seconds); // every frame; without frames (closed window) the patch simply jumps to its end
    void finish();                // jumps to the end
    void cancel();                // something else sets the patch now; from any thread
    void release(ParamId);        // the user took this knob
    void setArrival(ParamId id, double seconds) { if (isPatch(id)) arrival_[(size_t) id] = seconds; }

    bool drawing() const { return drawing_; } // the background work is not done yet
    bool busy() const { return drawing_ || moving_; }
    double elapsed() const { return pressedAt_ < 0 ? 0.0 : now_ - pressedAt_; } // since the signal left
    float signal(ParamId) const;  // 0..1: brightness of the way to this knob
    float arriving(ParamId) const; // 0..1: the knob is taking its new value

    void writeTargets(juce::ValueTree&) const; // a project saved during the glide gets the finished patch

private:
    struct Move { bool active = false, gesture = false; float from = 0, to = 0, last = 0; };
    static bool isPatch(ParamId id) { return (int) id < kNumPatchParams; }
    juce::RangedAudioParameter& parameter(size_t i) const { return *parameters_[i]; }
    void begin(const Patch&);
    void set(size_t i, float norm);
    void stop();
    void timerCallback() override { finish(); }

    juce::AudioProcessorValueTreeState& state_;
    PresetManager& presets_;
    std::array<juce::RangedAudioParameter*, kNumPatchParams> parameters_{};
    std::array<Move, kNumPatchParams> moves_{};
    std::array<double, kNumPatchParams> arrival_{}, start_{};
    double now_ = 0, pressedAt_ = -1;
    bool drawing_ = false, moving_ = false;
    int job_ = 0;
    Character drawn_ = Character::random;
    std::atomic<bool> cancelled_{false};

    Rng rng_; // these two belong to the background thread
    Randomiser randomiser_;
    juce::CriticalSection lock_;
    std::pair<int, Patch> result_{-1, {}};
    juce::ThreadPool pool_{juce::ThreadPoolOptions{}.withThreadName("Random patch").withNumberOfThreads(1)};
};

} // namespace ssv4
