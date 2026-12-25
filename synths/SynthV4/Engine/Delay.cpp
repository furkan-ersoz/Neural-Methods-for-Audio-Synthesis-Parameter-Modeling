#include "Delay.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

void Delay::prepare(double sampleRate) {
    rate_ = (float) sampleRate;
    for (auto& c : channels_) c.line.assign((size_t) std::ceil(sampleRate * kMaxMs / 1000.0) + 2, 0.0f);
    lowEase_ = 1.0f - std::exp(-6.2831853f * 9000.0f / rate_);
    highEase_ = 1.0f - std::exp(-6.2831853f * 40.0f / rate_);
    fadeStep_ = 1.0f / (0.03f * rate_);
    reset();
}

void Delay::reset() noexcept {
    for (auto& c : channels_) {
        std::fill(c.line.begin(), c.line.end(), 0.0f);
        c.low = c.high = 0.0f;
    }
    write_ = 0;
    fade_ = 1.0f;
    wetPeak_ = 0.0f;
    started_ = false;
}

void Delay::process(float* left, float* right, int n, float timeMs, float feedback, float mix) noexcept {
    const int size = (int) channels_[0].line.size();
    const int wanted = std::clamp((int) std::lround(timeMs * rate_ / 1000.0f), 1, size - 1);
    if (!started_) {
        tap_ = nextTap_ = wanted;
        mix_ = mix;
        started_ = true;
    }
    if (fade_ >= 1.0f && wanted != tap_) {
        nextTap_ = wanted;
        fade_ = 0.0f;
    }
    const MixGains from(mix_), to(mix);
    mix_ = mix;
    float* io[2] = {left, right};
    wetPeak_ = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = (float) (i + 1) / (float) n;
        const float dry = from.dry + t * (to.dry - from.dry), wet = from.wet + t * (to.wet - from.wet);
        for (int k = 0; k < 2; ++k) {
            auto& c = channels_[k];
            const auto read = [&](int tap) { const int at = write_ - tap; return c.line[(size_t) (at < 0 ? at + size : at)]; };
            float echo = read(tap_);
            if (fade_ < 1.0f) echo += fade_ * (read(nextTap_) - echo);
            const float x = io[k][i];
            // Only repeats pass the filters, so each one is a little softer than the last.
            c.low += lowEase_ * (echo - c.low);
            if (std::abs(c.low) < 1e-15f) c.low = 0.0f; // a fading tail must not end in slow denormals
            c.high += highEase_ * (c.low - c.high);
            c.line[(size_t) write_] = x + feedback * (c.low - c.high);
            const float out = wet * echo;
            wetPeak_ = std::max(wetPeak_, std::abs(out));
            io[k][i] = dry * x + out;
        }
        if (fade_ < 1.0f) {
            fade_ = std::min(1.0f, fade_ + fadeStep_);
            if (fade_ >= 1.0f) tap_ = nextTap_;
        }
        if (++write_ == size) write_ = 0;
    }
}

} // namespace ssv4
