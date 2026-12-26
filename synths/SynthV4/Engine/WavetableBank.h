#pragma once
#include "Fft.h"
#include "Params.gen.h"
#include <array>
#include <cstddef>
#include <vector>

namespace ssv4 {

// 8 tables x 64 frames, each stored once per octave with everything above its harmonic limit removed.
// Built in code, shared read-only by every voice and plugin instance.
class WavetableBank {
public:
    static constexpr int kTables = 8, kFrames = 64, kLevels = 11, kMaxHarmonics = 1024, kMaxSize = 4096;
    static constexpr float kRms = 0.5f; // every frame has this level before band-limiting

    static const WavetableBank& shared(); // first call builds the tables; never make it from the audio thread

    static constexpr int harmonics(int level) { return kMaxHarmonics >> level; }
    static constexpr int size(int level) {
        const int h = harmonics(level);
        return h >= 1024 ? 4096 : h >= 256 ? 2048 : h >= 128 ? 1024 : 512;
    }
    const float* cycle(Table table, int frame, int level) const noexcept {
        return data_.data() + ((size_t) table * kFrames + (size_t) frame) * frameSize_ + offsets_[(size_t) level];
    }
    const Fft& fft() const noexcept { return fft_; }

private:
    WavetableBank();

    Fft fft_;
    std::array<size_t, kLevels> offsets_{};
    size_t frameSize_ = 0;
    std::vector<float> data_;
};

} // namespace ssv4
