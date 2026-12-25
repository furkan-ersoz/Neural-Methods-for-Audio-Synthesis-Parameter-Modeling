#include "Envelope.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

namespace {
constexpr float kAttackGoal = 1.3f;  // aims past full level for a slightly rounded, punchy rise
constexpr float kSilence = 3.0e-6f;  // -110 dB
}

void Envelope::prepare(double sampleRate) noexcept {
    rate_ = (float) sampleRate;
    smoothing_ = 1.0f - std::exp(-1.0f / (0.0002f * rate_));
    settings_ = {-1, -1, 0, -1};
    control({});
    stage_ = Stage::idle;
    level_ = smooth1_ = smooth2_ = 0;
}

void Envelope::start() noexcept {
    stage_ = Stage::attack;
    level_ = smooth1_ = smooth2_ = 0;
}

void Envelope::control(const EnvelopeSettings& s) noexcept {
    const auto fall = [this](float ms) { return std::exp(-6.9077553f / (std::max(ms, 0.1f) * 0.001f * rate_)); };
    if (s.attackMs != settings_.attackMs)
        attack_ = 1.0f - std::exp(std::log(1.0f - 1.0f / kAttackGoal) / (std::max(s.attackMs - 0.4f, 0.3f) * 0.001f * rate_)); // the smoother adds the 0.4 ms back
    if (s.decayMs != settings_.decayMs) decay_ = fall(s.decayMs);
    if (s.releaseMs != settings_.releaseMs) release_ = fall(s.releaseMs);
    settings_ = s;
}

inline float Envelope::next() noexcept {
    switch (stage_) {
        case Stage::idle: return 0.0f;
        case Stage::attack:
            level_ += attack_ * (kAttackGoal - level_);
            if (level_ >= 1.0f) { level_ = 1.0f; stage_ = Stage::decay; }
            break;
        case Stage::decay: level_ = settings_.sustain + (level_ - settings_.sustain) * decay_; break;
        case Stage::release: level_ *= release_; break;
    }
    smooth1_ += smoothing_ * (level_ - smooth1_);
    smooth2_ += smoothing_ * (smooth1_ - smooth2_);
    if (stage_ == Stage::release && level_ < kSilence && smooth2_ < 2.0f * kSilence) {
        stage_ = Stage::idle;
        level_ = smooth1_ = smooth2_ = 0.0f;
    }
    return smooth2_;
}

void Envelope::render(float* out, int n) noexcept { for (int i = 0; i < n; ++i) out[i] = next(); }

float Envelope::advance(int n) noexcept {
    for (int i = 0; i < n; ++i) next();
    return smooth2_;
}

} // namespace ssv4
