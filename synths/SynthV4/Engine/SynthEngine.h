#pragma once
#include "Decimator.h"
#include "VoiceManager.h"
#include <array>
#include <cstdint>

namespace ssv4 {

// Everything except prepare() is safe on the audio thread. Hosts call midi() between render() calls, so splitting the
// block at each event gives sample-accurate timing. Audio is computed in fixed ticks, one tick behind the input, which
// makes the result independent of the host's block size.
class SynthEngine {
public:
    SynthEngine() = default;

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setParam(ParamId id, float value) noexcept { patch_.set(id, value); }
    float param(ParamId id) const noexcept { return patch_.raw(id); }
    void midi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept;
    void render(float* left, float* right, int numSamples) noexcept;

    int latencySamples() const noexcept { return kTick + Decimator::kLatency; }
    int soundingVoices() const noexcept { return voices_.sounding(); }
    bool isSounding(int note) const noexcept { return voices_.isSounding(note); }

private:
    static constexpr int kTick = kControlTick / kOversampling;
    struct Event { std::uint8_t status, data1, data2, offset; };

    void applyEvents() noexcept;
    void apply(const Event&) noexcept;
    void renderTick() noexcept;

    PatchState patch_;
    VoiceContext context_;
    VoiceManager voices_;
    Decimator decimator_;

    std::array<Event, 256> events_{};
    int numEvents_ = 0;
    std::array<float, kTick> outLeft_{}, outRight_{};
    int position_ = 0;

    float bend_ = 0.0f, bendNow_ = 0.0f, wheel_ = 0.0f, wheelNow_ = 0.0f, vibratoPhase_ = 0.0f;
    float controllerEase_ = 0.1f, vibratoStep_ = 0.0f;
};

} // namespace ssv4
