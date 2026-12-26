#pragma once
#include "Decimator.h"
#include "Delay.h"
#include "Limiter.h"
#include "Reverb.h"
#include "UiState.h"
#include "VoiceManager.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace ssv4 {

// Everything except prepare() is safe on the audio thread. Hosts call midi() between render() calls, so splitting the
// block at each event gives sample-accurate timing. Audio is computed in fixed ticks, one tick behind the input, which
// makes the result independent of the host's block size.
class SynthEngine {
public:
    SynthEngine() = default;

    void prepare(double sampleRate, int maxBlockSize);
    void reset(std::uint32_t noteSeed = 0) noexcept; // the seed chooses the noise of the notes that follow
    void setParam(ParamId id, float value) noexcept { patch_.set(id, value); }
    float param(ParamId id) const noexcept { return patch_.raw(id); }
    void midi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept;
    void render(float* left, float* right, int numSamples) noexcept;

    int latencySamples() const noexcept { return kTick + Decimator::kLatency + limiter_.latency(); }
    double tailSeconds() const noexcept; // how long the sound goes on after the last note ends
    int soundingVoices() const noexcept { return voices_.sounding(); }
    bool isSounding(int note) const noexcept { return voices_.isSounding(note); }

    void setUiEnabled(bool on) noexcept { uiEnabled_.store(on, std::memory_order_relaxed); } // from any thread
    TripleBuffer<UiState>& ui() noexcept { return ui_; }                                    // fetch from one thread only

private:
    static constexpr int kTick = kControlTick / kOversampling;
    struct Event { std::uint8_t status, data1, data2, offset; };

    void applyEvents() noexcept;
    void apply(const Event&) noexcept;
    void renderTick() noexcept;
    void updateUi() noexcept;

    PatchState patch_;
    VoiceContext context_;
    VoiceManager voices_;
    Decimator decimator_;
    Delay delay_;
    Reverb reverb_;
    Limiter limiter_;

    std::array<Event, 256> events_{};
    int numEvents_ = 0;
    std::array<float, kTick> outLeft_{}, outRight_{};
    int position_ = 0;

    float bend_ = 0.0f, bendNow_ = 0.0f, wheel_ = 0.0f, wheelNow_ = 0.0f, vibratoPhase_ = 0.0f;
    float controllerEase_ = 0.1f, vibratoStep_ = 0.0f;

    bool cutting_ = false;
    float cut_ = 0.0f, cutStep_ = 0.1f, volumeNow_ = 1.0f; // all sound off: fades everything, then empties the effects

    TripleBuffer<UiState> ui_;
    std::atomic<bool> uiEnabled_{false};
    std::array<float, UiState::kScope> scope_{};
    int scopeAt_ = 0, uiTicks_ = 0, uiInterval_ = 45;
    float voicePeak_ = 0, delayPeak_ = 0, reverbPeak_ = 0, outputPeak_ = 0, limiterGain_ = 1;
};

} // namespace ssv4
