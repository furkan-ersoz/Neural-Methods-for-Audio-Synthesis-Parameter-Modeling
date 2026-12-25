#pragma once
#include <vector>

namespace ssv4 {

// Looks 1 ms ahead so the gain is already down when a peak arrives. Below the ceiling the signal passes bit-exact.
class Limiter {
public:
    static constexpr float kCeiling = 0.96605088f; // -0.3 dBFS

    void prepare(double sampleRate);
    void reset() noexcept;
    void process(float* left, float* right, int n) noexcept;
    int latency() const noexcept { return window_ - 1; }
    static int latencyFor(double sampleRate) noexcept { return (int) (sampleRate * 0.001 + 0.5) - 1; }
    float gain() const noexcept { return gain_; }

private:
    std::vector<float> left_, right_, held_, eased_; // rings of `window_` samples
    int window_ = 44, at_ = 0;
    float release_ = 0.0003f, state_ = 1.0f, gain_ = 1.0f;
    int calm_ = 0; // samples since anything needed limiting
};

} // namespace ssv4
