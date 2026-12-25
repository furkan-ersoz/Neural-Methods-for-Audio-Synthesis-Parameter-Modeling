#include "Filter.h"
#include "Oscillator.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace ssv4 {

namespace {

constexpr float kPi = 3.14159265f, kButterworth = 1.41421356f;
constexpr float kMaxQ = 12.0f;

float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Level that brings a saturated sine of typical size back to its original loudness.
float driveLevel(float gain) {
    constexpr int points = 32;
    constexpr float amplitude = 0.5f;
    float sum = 0;
    for (int i = 0; i < points; ++i) {
        const float u = gain * amplitude * std::sin(kPi * ((float) i + 0.5f) / points);
        sum += u * u / (1.0f + u * u);
    }
    return amplitude * std::sqrt(0.5f / (sum / points));
}

} // namespace

float Filter::cutoffGain(float cutoff, float rate) noexcept {
    return std::tan(kPi * std::clamp(cutoff, 16.0f, std::min(22000.0f, rate * 0.45f)) / rate);
}

void Filter::design(const FilterSettings& s, float rate, Stage& first, Stage& second) noexcept {
    const float res = std::clamp(s.resonance, 0.0f, 1.0f);
    const float bite = std::pow(res, 0.65f); // the peak should already be heard early in the knob's travel
    const auto damping = [bite](float q) { return 1.0f / (q * std::pow(kMaxQ / q, bite)); };
    // The bilinear transform forces a low-pass to zero at Nyquist; a trace of the input restores the analogue slope.
    const float w = 0.5f * rate / std::clamp(s.cutoff, 16.0f, 22000.0f);
    const float open = s.cutoff / 22000.0f, share = std::max(0.0f, 1.0f - open * open); // nothing to restore when wide open
    const auto lowPass = [w, share](float k, float gain) {
        const float edge = share / std::sqrt((1.0f - w * w) * (1.0f - w * w) + k * k * w * w);
        return Mix{-gain * edge, 0, 0, gain * (1.0f + edge)};
    };
    const float trim = 1.0f - 0.4f * res * res; // a little less body leaves room for the peak
    first.kTarget = damping(1.0f / kButterworth);
    second.kTarget = kButterworth;
    second.mixTarget = {1, 0, 0, 0};
    switch (s.type) {
        case FilterType::off: first.mixTarget = {1, 0, 0, 0}; break;
        case FilterType::lp12: first.mixTarget = lowPass(first.kTarget, trim); break;
        case FilterType::lp24:
            first.kTarget = 1.0f / 0.54119610f;
            first.mixTarget = lowPass(first.kTarget, trim);
            second.kTarget = damping(1.30656296f);
            second.mixTarget = lowPass(second.kTarget, 1.0f);
            break;
        case FilterType::hp12: first.mixTarget = {trim, -trim, 0, -trim}; break;
        // The peak rises as the band narrows, so wide-band material keeps its loudness.
        case FilterType::bp12: first.mixTarget = {0, 0, std::sqrt(first.kTarget * kButterworth), 0}; break;
        case FilterType::notch: first.mixTarget = {1, -1, 0, 0}; break;
    }
}

float Filter::magnitude(const FilterSettings& s, float hz, float rate) noexcept {
    Stage stages[2];
    design(s, rate, stages[0], stages[1]);
    const float g = cutoffGain(s.cutoff, rate);
    const std::complex<float> p(0.0f, std::tan(kPi * std::min(hz, rate * 0.49f) / rate) / g);
    std::complex<float> h = 1.0f;
    for (const auto& stage : stages) {
        const auto low = 1.0f / (p * p + stage.kTarget * p + 1.0f), band = p * low;
        const auto& m = stage.mixTarget;
        h *= m.dry + band * (m.bandDamped * stage.kTarget + m.band) + low * m.low;
    }
    return std::abs(h);
}

void Filter::prepare(double oversampledRate) {
    rate_ = (float) oversampledRate;
    ease_ = 1.0f - std::exp(-(float) kControlTick / (0.002f * rate_)); // 2 ms towards a new type or drive
    reset();
    control({}, true);
}

void Filter::reset() noexcept {
    for (auto& s : stages_) { s.s1 = {}; s.s2 = {}; }
    previous_ = {};
}

void Filter::control(const FilterSettings& s, bool immediately) noexcept {
    gTarget_ = cutoffGain(s.cutoff, rate_);
    std::array<Stage, 2> wanted;
    design(s, rate_, wanted[0], wanted[1]);

    const float drive = s.type == FilterType::off ? 0.0f : std::clamp(s.drive, 0.0f, 24.0f);
    if (drive != drive_ || immediately) {
        drive_ = drive;
        driveGainTarget_ = std::pow(10.0f, drive / 20.0f);
        driveLevelTarget_ = driveLevel(driveGainTarget_);
        driveMixTarget_ = smooth(drive / 4.0f);
    }

    const float e = immediately ? 1.0f : ease_;
    const auto ease = [e](float from, float to) {
        const float x = from + e * (to - from);
        return std::abs(x - to) < 1e-5f ? to : x; // land exactly, so "off" really is a bypass
    };
    for (size_t i = 0; i < 2; ++i) {
        auto& stage = stages_[i];
        const auto &from = stage.mixTarget, &to = wanted[i].mixTarget;
        stage.mixTarget = {ease(from.dry, to.dry), ease(from.bandDamped, to.bandDamped), ease(from.band, to.band), ease(from.low, to.low)};
        stage.kTarget = ease(stage.kTarget, wanted[i].kTarget);
        if (immediately) { stage.mix = stage.mixTarget; stage.k = stage.kTarget; }
    }
    if (immediately) {
        g_ = gTarget_;
        driveGain_ = driveGainTarget_;
        driveLevel_ = driveLevelTarget_;
        driveMix_ = driveMixTarget_;
    }
}

void Filter::process(float* left, float* right, int n) noexcept {
    float* channels[] = {left, right};
    const float unit = 1.0f / (float) n;

    if (driveMix_ != 0.0f || driveMixTarget_ != 0.0f) {
        const float gainEnd = driveGain_ + ease_ * (driveGainTarget_ - driveGain_), levelEnd = driveLevel_ + ease_ * (driveLevelTarget_ - driveLevel_);
        float mixEnd = driveMix_ + ease_ * (driveMixTarget_ - driveMix_);
        if (std::abs(mixEnd - driveMixTarget_) < 1e-5f) mixEnd = driveMixTarget_;
        for (size_t c = 0; c < 2; ++c) {
            float before = previous_[c];
            for (int i = 0; i < n; ++i) {
                const float t = (float) (i + 1) * unit;
                const float gain = driveGain_ + t * (gainEnd - driveGain_), level = driveLevel_ + t * (levelEnd - driveLevel_), mix = driveMix_ + t * (mixEnd - driveMix_);
                // x / sqrt(1 + x^2), averaged between consecutive samples in closed form to suppress aliasing.
                const float x = channels[c][i], a = gain * x, b = gain * before;
                const float shaped = level * (a + b) / (std::sqrt(1.0f + a * a) + std::sqrt(1.0f + b * b));
                channels[c][i] = x + mix * (shaped - 0.5f * (x + before));
                before = x;
            }
            previous_[c] = before;
        }
        driveGain_ = gainEnd;
        driveLevel_ = levelEnd;
        driveMix_ = mixEnd;
    } else {
        previous_ = {left[n - 1], right[n - 1]};
        driveGain_ = driveGainTarget_;
        driveLevel_ = driveLevelTarget_;
    }

    const float gStep = (gTarget_ - g_) * unit;
    for (auto& stage : stages_) {
        const Mix &m0 = stage.mix, &m1 = stage.mixTarget;
        const auto bypassed = [](const Mix& m) { return m.dry == 1.0f && m.bandDamped == 0.0f && m.band == 0.0f && m.low == 0.0f; };
        if (bypassed(m0) && bypassed(m1)) {
            stage.s1 = stage.s2 = {};
            stage.k = stage.kTarget;
            continue;
        }
        const float kStep = (stage.kTarget - stage.k) * unit;
        for (int i = 0; i < n; ++i) {
            const float t = (float) (i + 1);
            const float g = g_ + gStep * t, k = stage.k + kStep * t, u = t * unit;
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float dry = m0.dry + u * (m1.dry - m0.dry), low = m0.low + u * (m1.low - m0.low);
            const float band = (m0.bandDamped + u * (m1.bandDamped - m0.bandDamped)) * k + m0.band + u * (m1.band - m0.band);
            for (size_t c = 0; c < 2; ++c) {
                const float x = channels[c][i], v3 = x - stage.s2[c];
                const float v1 = a1 * stage.s1[c] + a2 * v3, v2 = stage.s2[c] + a2 * stage.s1[c] + a3 * v3;
                stage.s1[c] = 2.0f * v1 - stage.s1[c];
                stage.s2[c] = 2.0f * v2 - stage.s2[c];
                channels[c][i] = dry * x + band * v1 + low * v2;
            }
        }
        stage.k = stage.kTarget;
        stage.mix = stage.mixTarget;
    }
    g_ = gTarget_;
}

} // namespace ssv4
