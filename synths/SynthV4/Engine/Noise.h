#pragma once
#include <array>
#include <cstdint>

namespace ssv4 {

struct NoiseCoefficients { float lowPass = 1.0f, highPass = 0.0f, gain = 0.0f; };

// Maps color 0 (dark) .. 0.5 (white) .. 1 (bright) to filter coefficients whose loudness is equal at every setting.
class NoiseColors {
public:
    void prepare(double sampleRate);
    NoiseCoefficients at(float color) const noexcept;

private:
    static constexpr int kPoints = 65;
    std::array<NoiseCoefficients, kPoints> points_{};
};

class Noise {
public:
    void start(std::uint32_t seed) noexcept;
    void render(float* left, float* right, int n, const NoiseCoefficients&) noexcept; // overwrites

private:
    struct Channel { std::uint32_t state = 1; float low = 0.0f, high = 0.0f; };
    std::array<Channel, 2> channels_;
};

} // namespace ssv4
