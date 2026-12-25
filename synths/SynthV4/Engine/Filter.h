#pragma once
#include "Params.gen.h"
#include <array>

namespace ssv4 {

struct FilterSettings {
    FilterType type = FilterType::lp24;
    float cutoff = 20000.0f;  // Hz, modulation and key tracking included
    float resonance = 0.0f;   // 0..1
    float drive = 0.0f;       // dB
};

// Drive into two zero-delay state-variable stages; the second one only shapes LP24.
class Filter {
public:
    void prepare(double oversampledRate);
    void reset() noexcept;
    void control(const FilterSettings&, bool immediately) noexcept;
    void process(float* left, float* right, int n) noexcept;

    // Magnitude of the filter (without drive) at a frequency, from the same coefficients the audio uses.
    static float magnitude(const FilterSettings&, float hz, float oversampledRate) noexcept;

private:
    // Output of a stage = input * dry + band * (bandDamped * k + band) + low * low
    struct Mix { float dry = 1, bandDamped = 0, band = 0, low = 0; };
    struct Stage {
        float k = 1.41421356f, kTarget = 1.41421356f;
        Mix mix, mixTarget;
        std::array<float, 2> s1{}, s2{};
    };
    static void design(const FilterSettings&, float rate, Stage& first, Stage& second) noexcept;
    static float cutoffGain(float cutoff, float rate) noexcept;

    float rate_ = 88200.0f, ease_ = 0.2f;
    float g_ = 0.0f, gTarget_ = 0.0f;
    std::array<Stage, 2> stages_;

    float drive_ = 0.0f, driveGain_ = 1.0f, driveLevel_ = 1.0f, driveMix_ = 0.0f;
    float driveGainTarget_ = 1.0f, driveLevelTarget_ = 1.0f, driveMixTarget_ = 0.0f;
    std::array<float, 2> previous_{};
};

} // namespace ssv4
