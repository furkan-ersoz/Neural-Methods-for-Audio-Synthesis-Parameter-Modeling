#pragma once
#include "ParamCodec.h"
#include <array>
#include <cstdint>

namespace ssv4 {

// Everything except prepare() is safe on the audio thread. Hosts call midi() between render() calls,
// so splitting the block at each event gives sample-accurate timing.
class SynthEngine {
public:
    SynthEngine();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setParam(ParamId id, float value) noexcept;
    float param(ParamId id) const noexcept { return params_[(std::size_t) id]; }
    void midi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept;
    void render(float* left, float* right, int numSamples) noexcept;
    int latencySamples() const noexcept { return 0; }

private:
    std::array<float, kNumParams> params_{};
    double sampleRate_ = 44100.0;
};

} // namespace ssv4
