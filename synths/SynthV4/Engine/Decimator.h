#pragma once
#include "Oscillator.h"
#include <array>

namespace ssv4 {

// Linear-phase low-pass that brings the summed voices back to the host rate.
class Decimator {
public:
    static constexpr int kTaps = 193;
    static constexpr int kLatency = (kTaps - 1) / 2 / kOversampling; // output samples
    static_assert((kTaps - 1) / 2 % kOversampling == 0);

    void prepare();
    void reset() noexcept;
    void process(const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numOutput) noexcept;

private:
    std::array<float, kTaps> taps_{};
    std::array<float, 2 * kTaps> left_{}, right_{}; // written twice so the newest kTaps samples are always contiguous
    int position_ = 0;
};

} // namespace ssv4
