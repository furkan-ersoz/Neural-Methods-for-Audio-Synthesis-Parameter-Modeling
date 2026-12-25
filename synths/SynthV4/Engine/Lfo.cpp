#include "Lfo.h"
#include <cmath>

namespace ssv4 {

void Lfo::start(std::uint32_t seed) noexcept {
    phase_ = value_ = 0.0f;
    seed_ = seed;
    cycle_ = 0;
    started_ = false;
}

float Lfo::shapeAt(LfoShape shape, float p, std::uint32_t seed, std::uint32_t cycle) noexcept {
    switch (shape) {
        case LfoShape::sine: return std::sin(6.2831853f * p);
        case LfoShape::triangle: return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        case LfoShape::saw: return 1.0f - 2.0f * p;
        case LfoShape::square: return p < 0.5f ? 1.0f : -1.0f;
        case LfoShape::sampleHold: {
            std::uint32_t x = (seed * 0x9E3779B9u) ^ (cycle * 0x85EBCA6Bu + 0x6A09E667u);
            x = (x ^ (x >> 15)) * 0x2C1B3C6Du;
            x = (x ^ (x >> 12)) * 0x297A2D39u;
            x ^= x >> 15;
            return (float) (std::int32_t) x * (1.0f / 2147483648.0f);
        }
    }
    return 0.0f;
}

float Lfo::advance(float hz, LfoShape shape, int n) noexcept {
    const float goal = shapeAt(shape, phase_, seed_, cycle_);
    value_ = started_ ? value_ + (1.0f - std::exp(-(float) n / (0.001f * rate_))) * (goal - value_) : goal;
    started_ = true;
    phase_ += hz * (float) n / rate_;
    if (phase_ >= 1.0f) { phase_ -= 1.0f; ++cycle_; }
    return value_;
}

} // namespace ssv4
