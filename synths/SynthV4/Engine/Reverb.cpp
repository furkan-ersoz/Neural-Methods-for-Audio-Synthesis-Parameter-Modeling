#include "Reverb.h"
#include "Delay.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

namespace {
// Mutually prime at 44.1 kHz, spread over 30-85 ms.
constexpr float kLineSamples[] = {1327, 1523, 1787, 2087, 2411, 2797, 3251, 3733};
constexpr float kDiffuserSamples[2][4] = {{142, 107, 379, 277}, {157, 113, 367, 293}};
constexpr float kLeft[] = {1, 1, -1, -1, 1, 1, -1, -1}; // orthogonal, for a wide image
constexpr float kRight[] = {1, -1, -1, 1, 1, -1, -1, 1};
}

void Reverb::prepare(double sampleRate) {
    rate_ = (float) sampleRate;
    const float scale = rate_ / 44100.0f;
    depth_ = 5.0f * scale;
    for (size_t c = 0; c < 2; ++c)
        for (size_t i = 0; i < kDiffusers; ++i)
            diffusers_[c][i].line.assign((size_t) std::lround(kDiffuserSamples[c][i] * scale), 0.0f);
    const size_t size = (size_t) std::lround(kLineSamples[kLines - 1] * scale + 4.0f * depth_) + 8;
    for (size_t i = 0; i < kLines; ++i) {
        lines_[i].data.assign(size, 0.0f);
        lines_[i].length = std::round(kLineSamples[i] * scale);
        lines_[i].step = (0.31f + 0.083f * (float) i) / rate_;
    }
    damping_ = 1.0f - std::exp(-6.2831853f * std::min(11000.0f, 0.4f * rate_) / rate_);
    rumbleEase_ = 1.0f - std::exp(-6.2831853f * 60.0f / rate_);
    reset();
}

void Reverb::reset() noexcept {
    for (auto& channel : diffusers_)
        for (auto& d : channel) { std::fill(d.line.begin(), d.line.end(), 0.0f); d.at = 0; }
    for (size_t i = 0; i < kLines; ++i) {
        std::fill(lines_[i].data.begin(), lines_[i].data.end(), 0.0f);
        lines_[i].low = 0.0f;
        lines_[i].phase = (float) i / (float) kLines;
    }
    tones_ = {};
    rumble_ = {};
    write_ = 0;
    decay_ = tone_ = -1.0f;
    wetPeak_ = 0.0f;
    started_ = false;
}

void Reverb::process(float* left, float* right, int n, float decaySeconds, float toneHz, float mix) noexcept {
    if (decaySeconds != decay_) {
        decay_ = decaySeconds;
        for (auto& line : lines_) line.gain = std::pow(10.0f, -3.0f * line.length / (rate_ * decay_));
        // A longer tail stacks up more energy; take back part of it so the knob changes length more than loudness.
        levelGoal_ = 0.42f * std::pow(decay_, -0.2f);
    }
    if (toneHz != tone_) {
        tone_ = toneHz;
        g_ = std::tan(3.14159265f * std::min(tone_, 0.45f * rate_) / rate_);
        a1_ = 1.0f / (1.0f + g_ * (g_ + 1.41421356f));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }
    if (!started_) { mix_ = mix; level_ = levelGoal_; started_ = true; }
    const MixGains from(mix_), to(mix);
    mix_ = mix;
    const float levelStep = (levelGoal_ - level_) / (float) n;
    const int size = (int) lines_[0].data.size();
    wetPeak_ = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float in[2] = {left[i], right[i]};
        float fed[2];
        for (size_t c = 0; c < 2; ++c) {
            rumble_[c] += rumbleEase_ * (in[c] - rumble_[c]);
            if (std::abs(rumble_[c]) < 1e-15f) rumble_[c] = 0.0f;
            fed[c] = in[c] - rumble_[c];
            for (auto& d : diffusers_[c]) fed[c] = d.process(fed[c]);
        }

        std::array<float, kLines> out;
        float mixed[2] = {0.0f, 0.0f};
        float sum = 0.0f;
        for (size_t k = 0; k < kLines; ++k) {
            auto& line = lines_[k];
            line.phase += line.step;
            if (line.phase >= 1.0f) line.phase -= 1.0f;
            const float triangle = line.phase < 0.5f ? 4.0f * line.phase - 1.0f : 3.0f - 4.0f * line.phase;
            const float at = line.length + depth_ * triangle * (1.5f - 0.5f * triangle * triangle);
            const int whole = (int) at;
            const float t = at - (float) whole;
            const auto read = [&](int d) { const int p = write_ - d; return line.data[(size_t) (p < 0 ? p + size : p)]; };
            const float a = read(whole), b = read(whole + 1);
            line.low += damping_ * (a + t * (b - a) - line.low);
            if (std::abs(line.low) < 1e-15f) line.low = 0.0f;
            out[k] = line.low * line.gain;
            sum += out[k];
            mixed[0] += kLeft[k] * line.low;
            mixed[1] += kRight[k] * line.low;
        }
        sum *= 2.0f / (float) kLines;
        for (size_t k = 0; k < kLines; ++k) lines_[k].data[(size_t) write_] = out[k] - sum + fed[k & 1];
        if (++write_ == size) write_ = 0;

        level_ += levelStep;
        const float t = (float) (i + 1) / (float) n;
        const float dry = from.dry + t * (to.dry - from.dry), wet = (from.wet + t * (to.wet - from.wet)) * level_;
        float* io[2] = {left, right};
        for (size_t c = 0; c < 2; ++c) {
            auto& s = tones_[c];
            const float v3 = mixed[c] - s.b, v1 = a1_ * s.a + a2_ * v3, v2 = s.b + a2_ * s.a + a3_ * v3;
            s.a = 2.0f * v1 - s.a;
            s.b = 2.0f * v2 - s.b;
            const float w = wet * v2;
            wetPeak_ = std::max(wetPeak_, std::abs(w));
            io[c][i] = dry * in[c] + w;
        }
    }
}

} // namespace ssv4
