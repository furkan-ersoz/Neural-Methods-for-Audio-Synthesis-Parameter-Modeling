#pragma once
#include "Noise.h"
#include "Oscillator.h"

namespace ssv4 {

struct SourceSettings {
    OscSettings a, b;
    float gainA = 0.0f, gainB = 0.0f, gainNoise = 0.0f; // linear, applied before mixing
    NoiseCoefficients noise;
};

// One voice's sound sources. FM taps B before its level, so B can shape A while staying inaudible itself.
class SourceMixer {
public:
    void prepare(double sampleRate, const WavetableBank&);
    void reset() noexcept { a_.reset(); b_.reset(); }
    void start(std::uint32_t seed, int staggerTicks) noexcept;
    void control(const SourceSettings&, CycleWorkspace&) noexcept; // before every kControlTick samples
    void render(float* left, float* right, int n) noexcept;        // overwrites, n <= kControlTick

    const Oscillator& oscillatorA() const noexcept { return a_; }
    const Oscillator& oscillatorB() const noexcept { return b_; }

private:
    struct Gain { float current = 0.0f, target = 0.0f; bool active() const { return current != 0.0f || target != 0.0f; } };
    static void add(float* left, float* right, const float* l, const float* r, int n, Gain&) noexcept;

    Oscillator a_, b_;
    Noise noise_;
    NoiseCoefficients noiseCoefficients_;
    Gain gainA_, gainB_, gainNoise_;
    bool started_ = false, fm_ = false;
};

} // namespace ssv4
