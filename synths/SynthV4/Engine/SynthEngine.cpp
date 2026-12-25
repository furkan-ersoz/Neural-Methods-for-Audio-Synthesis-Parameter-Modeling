#include "SynthEngine.h"
#include <algorithm>

namespace ssv4 {

SynthEngine::SynthEngine() {
    for (const auto& p : kParams) params_[(std::size_t) p.param] = p.def;
}

void SynthEngine::prepare(double sampleRate, int) {
    sampleRate_ = sampleRate;
    reset();
}

void SynthEngine::reset() noexcept {}

void SynthEngine::setParam(ParamId id, float value) noexcept { params_[(std::size_t) id] = ParamCodec::clamp(id, value); }

void SynthEngine::midi(std::uint8_t, std::uint8_t, std::uint8_t) noexcept {}

void SynthEngine::render(float* left, float* right, int numSamples) noexcept {
    std::fill_n(left, numSamples, 0.0f);
    std::fill_n(right, numSamples, 0.0f);
}

} // namespace ssv4
