#pragma once
#include "Envelope.h"
#include "Filter.h"
#include "Lfo.h"
#include "PatchState.h"
#include "SourceMixer.h"

namespace ssv4 {

// Modulation reach at 100% amount.
inline constexpr float kPitchDepth = 24.0f; // semitones
inline constexpr float kCutoffDepth = 5.0f; // octaves
inline constexpr int kNumModTargets = (int) ModTarget::level + 1;

// Everything voices share: scratch memory, noise colours and the performance pitch.
struct VoiceContext {
    void prepare(double sampleRate) { colors.prepare(sampleRate); }
    CycleWorkspace workspace;
    NoiseColors colors;
    float pitch = 0.0f; // semitones: tuning, pitch bend and mod-wheel vibrato
};

// What a voice is really doing right now, for the displays.
struct VoiceLive {
    float positionA = 0, warpA = 0, positionB = 0, cutoff = 20000, resonance = 0, pitch = 60;
    float env1 = 0, env2 = 0, lfo1 = 0, lfo2 = 0, lfo1Phase = 0, lfo2Phase = 0, level = 1;
    Envelope::Stage env1Stage = Envelope::Stage::idle, env2Stage = Envelope::Stage::idle;
};

class Voice {
public:
    void prepare(double sampleRate);
    void start(int note, float velocity, std::uint32_t seed, int staggerTicks) noexcept;
    void release() noexcept;
    void steal() noexcept; // fades out within 4 ms, whatever the envelope is doing
    void reset() noexcept { active_ = false; sources_.reset(); }

    // Adds n <= kControlTick oversampled samples.
    void render(float* left, float* right, int n, const PatchValues&, VoiceContext&) noexcept;

    bool active() const noexcept { return active_; }
    bool stolen() const noexcept { return stolen_; }
    bool released() const noexcept { return released_; }
    int note() const noexcept { return note_; }
    float loudness() const noexcept { return env1_.value() * live_.level * velocity_; }
    const VoiceLive& live() const noexcept { return live_; }
    const SourceMixer& sources() const noexcept { return sources_; }

private:
    SourceMixer sources_;
    Filter filter_;
    Envelope env1_, env2_;
    Lfo lfo1_, lfo2_;
    VoiceLive live_;

    bool active_ = false, released_ = false, stolen_ = false, fresh_ = true;
    int note_ = 60;
    float velocity_ = 1.0f, gain_ = 0.0f;
    float fade_ = 1.0f, fadeStep_ = 0.0f;
};

} // namespace ssv4
