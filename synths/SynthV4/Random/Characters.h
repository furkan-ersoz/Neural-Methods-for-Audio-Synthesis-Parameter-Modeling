#pragma once
#include "ParamCodec.h"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace ssv4 {

class SynthEngine;

// What a random patch should be like. "random" is every knob anywhere; the others are ranges with a distribution each.
enum class Character { random, dataGen, bass, lead, pad };
struct CharacterInfo { const char* id; const char* name; const char* tip; int note; }; // note: where it is usually played
inline constexpr CharacterInfo kCharacters[] = {
    {"random", "Random", "Every knob anywhere in its range", 57},
    {"datagen", "DataGen", "The way training sounds will be chosen: even over each knob, modules switched on by chance", 57},
    {"bass", "Bass", "Low, short and dry", 36},
    {"lead", "Lead", "Bright and steady, often with vibrato and echo", 67},
    {"pad", "Pad", "Slow, wide and spacious", 57},
};
inline constexpr int kNumCharacters = (int) std::size(kCharacters);

enum class Spread {
    knob,   // even over the knob's travel
    linear, // even over the real unit
    log,    // even over octaves of the real unit
    bell    // over the knob's travel, mostly near the middle of the range
};
struct Rule {
    ParamId id;
    Spread spread = Spread::knob;
    float low = 0, high = 0;                           // real units
    std::vector<std::pair<float, float>> choices = {}; // or: values and their weights
};
struct Group { float chance; std::vector<Rule> rules; }; // when the chance fails the parameters keep their defaults
const std::vector<Group>& groups(Character);

// Small and the same on every platform, so a seed always gives the same patch.
class Rng {
public:
    explicit Rng(std::uint64_t seed) : state_(seed) {}
    float next() noexcept; // 0 <= x < 1
private:
    std::uint64_t state_;
};

using Patch = std::array<float, kNumPatchParams>; // real units
Patch draw(Character, Rng&);

// Draws until the patch can be heard. Bass, Lead and Pad are also brought to the loudness of the factory presets by moving
// their source levels together. Nothing comes back if every try was too quiet: a rejected patch never leaves. Allocates and takes up to about a tenth of a second: not for the audio thread.
class Randomiser {
public:
    Randomiser();
    ~Randomiser();
    static constexpr double kSilent = -45; // LUFS
    std::optional<Patch> make(Character, Rng&, double silent = kSilent);
    double loudness(const Patch&, int note); // LUFS of a short note without effects and without a slow attack

private:
    double listen(const Patch&, int note, double seconds);
    std::unique_ptr<SynthEngine> engine_;
};

} // namespace ssv4
