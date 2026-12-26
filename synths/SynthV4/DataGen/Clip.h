#pragma once
#include "Characters.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace ssv4::datagen {

inline constexpr int kSampleRate = 44100, kClipSamples = 4 * kSampleRate, kVelocity = 100, kLowestNote = 24, kHighestNote = 84;
inline constexpr float kShortestNote = 0.2f, kLongestNote = 3.0f; // seconds
inline constexpr double kSilentDb = -50, kPeakDb = -1;            // dBFS; silence is the RMS of the loudest 400 ms of the mono mix
inline constexpr double kLoudWindow = 0.4;
inline constexpr double kLowestHz = 30; // of oscillator A, only for the DataGen character
inline constexpr int kMaxCandidates = 1000;

constexpr int countChoices() {
    int n = 0;
    for (int i = 0; i < kNumPatchParams; ++i) n += kParams[i].curve == Curve::choice;
    return n;
}
inline constexpr int kNumChoices = countChoices();

enum class Cause : std::uint32_t { slowAttack, filter, levelModulation, other, tooLow };
inline constexpr const char* kCauseNames[] = {"slow_attack", "filter", "level_modulation", "other", "too_low"};

// Both records are written to disk as they are.
struct Label {
    std::uint64_t seed;
    std::uint32_t noteSeed, rejected;
    std::int32_t note;
    float duration, gain, level; // seconds, linear, dBFS before the gain
    std::array<float, kNumPatchParams> values, knobs;
    std::array<std::int32_t, kNumChoices> choices;
};
struct Reject {
    std::uint64_t seed;
    std::uint32_t attempt, cause;
    std::int32_t note;
    float duration, level; // no level when too low: it was never played
    std::array<float, kNumPatchParams> values;
};
static_assert(sizeof(Label) == 8 + 4 * (6 + 2 * kNumPatchParams + kNumChoices));
static_assert(sizeof(Reject) == 8 + 4 * (5 + kNumPatchParams));

struct Candidate { Patch patch; int note; float duration; };
Candidate drawCandidate(Character, Rng&);
double fundamental(const Candidate&); // Hz of oscillator A without modulation
std::uint64_t clipSeed(std::uint64_t masterSeed, std::uint64_t index);

struct Clip {
    Label label;
    std::vector<std::int16_t> audio; // one channel after the other
    std::vector<Reject> rejects;
};

struct Sound {
    std::vector<std::int16_t> audio; // one channel after the other, peak at kPeakDb
    float gain, level;               // as in the label
};

// One per thread. Nothing a clip leaves behind reaches the next one.
class ClipMaker {
public:
    ClipMaker();
    ~ClipMaker();
    Clip make(std::uint64_t masterSeed, std::uint64_t index, Character, int channels);
    Sound render(const Candidate&, std::uint32_t noteSeed, int channels); // the same way a clip is played and written

private:
    double play(const Candidate&, std::uint32_t noteSeed); // fills the buffers, returns the level
    Sound written(double level, int channels) const;       // what the buffers hold, as it goes to disk
    Cause causeOf(Candidate, std::uint32_t noteSeed);

    std::unique_ptr<SynthEngine> engine_;
    std::vector<float> left_, right_, mono_;
};

// Flushes denormals like the plugin does. Slow on x86 otherwise.
class NoDenormals {
public:
    NoDenormals();
    ~NoDenormals();
private:
    std::uint64_t before_;
};

} // namespace ssv4::datagen
