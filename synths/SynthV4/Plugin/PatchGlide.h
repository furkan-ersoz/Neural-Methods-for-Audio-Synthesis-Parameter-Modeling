#pragma once
#include "Characters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

namespace ssv4 {

// Replaces the whole patch by moving there. A signal leaves its source (a preset, the Random module or the model) and travels along
// the cables; each knob glides to its new value once the signal reaches its module. The real parameters move, so what is
// seen is what is heard. Without an open editor the patch changes at once. Message thread only, except cancel().
class PatchGlide final : private juce::Timer {
public:
    enum class Source { preset, random, model };
    static constexpr int kNumSources = 3;
    static constexpr double kGlide = 0.55, kFade = 0.3; // seconds

    explicit PatchGlide(juce::AudioProcessorValueTreeState&);
    ~PatchGlide() override { stopTimer(); }

    int depart(Source);            // the signal leaves now; the patch may follow later under the returned ticket
    bool go(int ticket, const Patch&); // false if something else has replaced the patch since
    void abandon(int ticket);      // there will be no patch; everything stays as it is
    void advance(double seconds);  // every frame; without frames (hidden window) the patch jumps to its end
    void finish();                 // jumps to the end
    void cancel();                 // something else sets the parameters now; from any thread
    void release(ParamId);         // the user took this knob
    void setAnimated(bool);
    void setArrival(Source s, ParamId id, double seconds) { if (isPatch(id)) arrival_[(size_t) s][(size_t) id] = seconds; }

    int departures() const { return departures_; } // counts every whole patch that was asked for, projects included
    bool waiting() const { return waiting_; } // departed, but the patch is not known yet
    bool busy() const { return waiting_ || next_.has_value() || moving_; }
    double elapsed() const { return departedAt_ < 0 ? 0.0 : now_ - departedAt_; }
    float signal(Source, ParamId) const; // 0..1: brightness of the way to this knob
    float arriving(ParamId) const;       // 0..1: the knob is taking its new value

    void writeTargets(juce::ValueTree&) const; // a project saved during the glide gets the finished patch

private:
    struct Move { bool active = false, gesture = false; float from = 0, to = 0, last = 0; };
    static bool isPatch(ParamId id) { return (int) id < kNumPatchParams; }
    juce::RangedAudioParameter& parameter(size_t i) const { return *parameters_[i]; }
    void begin(const Patch&);
    void set(size_t i, float norm);
    void stop();
    void timerCallback() override { finish(); }

    std::array<juce::RangedAudioParameter*, kNumPatchParams> parameters_{};
    std::array<Move, kNumPatchParams> moves_{};
    std::array<std::array<double, kNumPatchParams>, kNumSources> arrival_{};
    std::array<double, kNumPatchParams> start_{};
    Source source_ = Source::preset;
    std::optional<Patch> next_;
    double now_ = 0, departedAt_ = -1;
    bool animated_ = false, waiting_ = false, moving_ = false;
    int ticket_ = 0;
    std::atomic<int> departures_{0};
    std::atomic<bool> cancelled_{false};
};

} // namespace ssv4
