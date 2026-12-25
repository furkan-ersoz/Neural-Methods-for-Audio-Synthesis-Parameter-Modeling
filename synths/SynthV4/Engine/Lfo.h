#pragma once
#include "Params.gen.h"
#include <cstdint>

namespace ssv4 {

// Starts at phase 0 with every note. Output is -1..1; steps are rounded over about a millisecond.
class Lfo {
public:
    void prepare(double sampleRate) noexcept { rate_ = (float) sampleRate; }
    void start(std::uint32_t seed) noexcept;
    float advance(float hz, LfoShape shape, int n) noexcept;
    float phase() const noexcept { return phase_; }

    static float shapeAt(LfoShape shape, float phase, std::uint32_t seed, std::uint32_t cycle) noexcept;

private:
    float rate_ = 88200.0f, phase_ = 0.0f, value_ = 0.0f;
    std::uint32_t seed_ = 1, cycle_ = 0;
    bool started_ = false;
};

} // namespace ssv4
