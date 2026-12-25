#pragma once
#include "ParamCodec.h"
#include <array>

namespace ssv4 {

// All parameters in the units the engine computes with: percent as 0..1, levels as linear gain, the filter cutoff as
// log2(Hz). Times stay in ms (reverb decay in s), pitch in semitones or cents, choices as their index.
class PatchValues {
public:
    float operator[](ParamId id) const noexcept { return v_[(std::size_t) id]; }
    float& operator[](ParamId id) noexcept { return v_[(std::size_t) id]; }
    template <class Enum> Enum choice(ParamId id) const noexcept { return (Enum) (int) (*this)[id]; }

private:
    std::array<float, kNumParams> v_{};
};

// Turns parameter changes into smooth movements so that turning a knob never zips.
class PatchState {
public:
    PatchState();
    void prepare(double oversampledRate);
    void set(ParamId id, float value) noexcept;
    float raw(ParamId id) const noexcept { return raw_[(std::size_t) id]; }
    void snap() noexcept { current_ = target_; }
    void snapVoiceParams() noexcept; // everything that no effect or output stage is still using
    void advance() noexcept;         // once per kControlTick
    const PatchValues& values() const noexcept { return current_; }

private:
    std::array<float, kNumParams> raw_{};
    PatchValues current_, target_;
    float ease_ = 0.05f;
};

} // namespace ssv4
