#include "Oscillator.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ssv4 {

namespace {

constexpr float kPi = 3.14159265f;
constexpr double kPhaseRange = 4294967296.0;
constexpr float kFmDepth = 0.8f;         // peak phase deviation in periods at 100% (modulation index 5)
constexpr float kModulatorHarmonics = 32.0f, kModulatorBand = 0.35f, kCarrierBand = 0.8f; // bands relative to bandLimit_
constexpr int kModulatorSize = 512, kMakeUpTicks = 8;
constexpr float kMaxMakeUp = 8.0f, kAudibleHz = 20000.0f;

// Uneven spacing keeps the copies from beating in step.
constexpr float kDetune[Oscillator::kCopies] = {0.0f, -1.0f, 0.97f, -0.57f, 0.55f, -0.20f, 0.19f};
constexpr float kPan[Oscillator::kCopies] = {0.0f, -1.0f, 1.0f, 0.7f, -0.7f, -0.4f, 0.4f};
constexpr float kStartPhase[Oscillator::kCopies] = {0.0f, 0.137f, 0.618f, 0.391f, 0.854f, 0.273f, 0.729f};

float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

float triangleFold(float x) {
    const float t = 0.25f * x + 0.25f;
    return 1.0f - 4.0f * std::abs(t - std::floor(t) - 0.5f);
}

std::uint32_t toPhase(float turns) { return (std::uint32_t) (std::int64_t) ((double) (turns - std::floor(turns)) * kPhaseRange); }

float partialWeight(float limit, int h) { return std::clamp(limit - (float) h + 1.0f, 0.0f, 1.0f); }

// RMS of the partials up to a (fractional) limit. Anything the ear cannot hear must not count as loudness.
double levelOf(const Complex* s, int n, float limit) {
    double energy = 0;
    for (int h = 1; h <= std::min(n / 2, (int) limit + 1); ++h)
        energy += (double) (partialWeight(limit, h) * (s[h].re * s[h].re + s[h].im * s[h].im));
    return std::sqrt(2.0 * energy) / n;
}

} // namespace

void Cycle::wrap() noexcept {
    // data[0] repeats the last sample so that a read around phase 0 needs no branch.
    data[0] = data[(size_t) size];
    data[(size_t) size + 1] = data[1];
    data[(size_t) size + 2] = data[2];
}

inline float Cycle::read(std::uint32_t phase) const noexcept {
    const std::uint64_t scaled = (std::uint64_t) phase * (std::uint32_t) size;
    const float* p = data.data() + (scaled >> 32);
    const float t = (float) (std::uint32_t) scaled * (float) (1.0 / kPhaseRange);
    const float c1 = 0.5f * (p[2] - p[0]);
    const float c2 = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3];
    const float c3 = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
    return ((c3 * t + c2) * t + c1) * t + p[1];
}

bool Oscillator::Key::matches(const Key& o) const noexcept {
    return table == o.table && warp == o.warp && std::abs(position - o.position) < 1e-5f && std::abs(amount - o.amount) < 1e-5f
        && std::abs(harmonics - o.harmonics) <= 0.005f * harmonics && std::abs(audible - o.audible) <= 0.03f * audible;
}

void Oscillator::prepare(double sampleRate, const WavetableBank& bank) {
    bank_ = &bank;
    oversampledRate_ = (float) (sampleRate * kOversampling);
    bandLimit_ = (float) std::min(sampleRate, 48000.0);
    const double fadeTicks = std::max(1.0, std::round(0.0029 * sampleRate * kOversampling / kControlTick));
    fadeStep_ = (float) (1.0 / (fadeTicks * kControlTick));
    offsetRate_ = 2.0f * kPi * 10.0f / oversampledRate_;
    start();
}

void Oscillator::start(int staggerTicks) noexcept {
    ticksToRebuild_ = staggerTicks;
    started_ = false;
    modulatorValid_ = false;
    cents_ = -1.0f;
    fmDepth_ = fmDepthTarget_ = 0.0f;
    offsetLeft_ = offsetRight_ = 0.0f;
    ticksToMakeUp_ = 0;
    for (size_t i = 0; i < kCopies; ++i) phase_[i] = toPhase(kStartPhase[i]);
}

int Oscillator::levelFor(float harmonics) const noexcept {
    int level = 0;
    while (level < WavetableBank::kLevels - 1 && (float) WavetableBank::harmonics(level) > harmonics) ++level;
    return level;
}

void Oscillator::updateUnison(float cents) noexcept {
    if (cents == cents_) return;
    cents_ = cents;
    const float sides = smooth(cents / 4.0f), width = std::min(1.0f, cents / 25.0f);
    const float gain = 1.0f / std::sqrt(1.0f + 6.0f * sides * sides);
    for (size_t i = 0; i < kCopies; ++i) {
        ratio_[i] = std::exp2(cents * kDetune[i] / 1200.0f);
        const float g = i == 0 ? gain : gain * sides;
        const float angle = (kPan[i] * width + 1.0f) * kPi * 0.25f;
        leftTarget_[i] = i == 0 ? g : g * std::cos(angle) * 1.41421356f;
        rightTarget_[i] = i == 0 ? g : g * std::sin(angle) * 1.41421356f;
    }
}

void Oscillator::control(const OscSettings& s, CycleWorkspace& work, bool buildModulator, const Oscillator* modulator) noexcept {
    frequency_ = std::clamp(s.frequency, 1.0f, oversampledRate_ * 0.45f);
    updateUnison(s.unisonCents);
    if (!started_) { left_ = leftTarget_; right_ = rightTarget_; }
    for (size_t i = 0; i < kCopies; ++i)
        increment_[i] = (std::uint32_t) ((double) (frequency_ * ratio_[i]) / (double) oversampledRate_ * kPhaseRange);

    Key key{s.table, s.warp, std::clamp(s.position, 0.0f, 1.0f), std::clamp(s.warpAmount, 0.0f, 1.0f), 0.0f, 0.0f};
    if (key.warp == WarpA::fm) {
        const float fmSlopeHz = modulator != nullptr ? modulator->modulatorSlopeHz() : 0.0f;
        // Keep the fastest instantaneous frequency inside the band, then keep only the partials that still fit.
        const float room = std::max(0.0f, 0.5f * bandLimit_ - frequency_);
        fmDepthTarget_ = std::min(kFmDepth * key.amount, room / std::max(fmSlopeHz, 1.0f));
        const float fastest = frequency_ + fmDepthTarget_ * fmSlopeHz;
        key.harmonics = std::max(1.0f, kCarrierBand * bandLimit_ / fastest);
        if (fmDepthTarget_ <= 0.0f || modulator == nullptr) key.warp = WarpA::off;
    } else {
        fmDepthTarget_ = 0.0f;
        if (key.amount <= 0.0f) key.warp = WarpA::off;
    }
    if (key.warp == WarpA::off) key.amount = 0.0f;
    else key.audible = std::max(1.0f, kAudibleHz / frequency_);
    if (key.warp == WarpA::fm) key.amount = 1.0f; // the period itself does not depend on the depth
    else key.harmonics = (float) WavetableBank::harmonics(levelFor(bandLimit_ / frequency_));
    // Warps can push most of their energy past hearing, where it would only cost headroom.
    if (key.warp != WarpA::off) key.harmonics = std::min(key.harmonics, 1.1f * key.audible);
    if (!started_) fmDepth_ = fmDepthTarget_;

    if (!buildModulator) modulator_.fade = 1.0f; // only FM moves this cross-fade on; left unfinished it would block every rebuild
    const bool fading = started_ && (player_.fade < 1.0f || modulator_.fade < 1.0f);
    const bool waiting = started_ && ticksToRebuild_ > 0;
    if (waiting) --ticksToRebuild_;
    if (!fading && !waiting) {
        const bool changed = !started_ || !key_.matches(key);
        if (changed) {
            build(key, work, player_.next());
            player_.swap(!started_);
            key_ = key;
        }
        const float limit = std::clamp(kModulatorBand * bandLimit_ / frequency_, 1.0f, kModulatorHarmonics);
        if (buildModulator && (changed || !modulatorValid_ || std::abs(limit - modulatorLimit_) > 0.02f * modulatorLimit_)) {
            modulatorLimit_ = limit;
            buildModulatorFrom(player_.cycles[(size_t) player_.current], work, modulator_.next());
            modulator_.swap(!modulatorValid_);
            modulatorValid_ = true;
        }
        if (!buildModulator) modulatorValid_ = false;
    }
    if (key.warp != WarpA::fm) {
        fmGainTarget_ = 1.0f;
        ticksToMakeUp_ = 0;
    } else if (--ticksToMakeUp_ < 0) {
        fmGainTarget_ = fmMakeUp(*modulator);
        ticksToMakeUp_ = kMakeUpTicks - 1;
    }
    if (!started_) fmGain_ = fmGainTarget_;
    started_ = true;
}

// Predicts how much level the coming two periods lose to FM, so that depth changes the timbre and not the loudness.
float Oscillator::fmMakeUp(const Oscillator& modulator) const noexcept {
    constexpr int points = 512;
    const Cycle& carrier = player_.cycles[(size_t) player_.current];
    const Cycle& shape = modulator.modulator_.cycles[(size_t) modulator.modulator_.current];
    const double scale = 2.0 / points;
    const auto step = (std::uint32_t) (scale * kPhaseRange);
    const auto modulatorStep = (std::uint32_t) (std::uint64_t) (scale * kPhaseRange * (double) modulator.frequency_ / (double) frequency_);
    std::uint32_t phase = phase_[0], modulatorPhase = modulator.phase_[0];
    float plain = 0, bent = 0, mean = 0;
    for (int i = 0; i < points; ++i, phase += step, modulatorPhase += modulatorStep) {
        const float a = carrier.read(phase);
        const float b = carrier.read(phase + (std::uint32_t) (std::int64_t) ((double) (shape.read(modulatorPhase) * fmDepthTarget_) * kPhaseRange));
        plain += a * a;
        bent += b * b;
        mean += b;
    }
    const float moving = std::max(bent - mean * mean / (float) points, 1e-9f);
    return std::min(std::sqrt(plain / moving), kMaxMakeUp);
}

void Oscillator::build(const Key& key, CycleWorkspace& work, Cycle& out) noexcept {
    const int level = levelFor(2.0f * key.harmonics - 0.01f); // smallest level holding every kept partial
    const int n = WavetableBank::size(level);
    const float x = key.position * (float) (WavetableBank::kFrames - 1);
    const int frame = std::min((int) x, WavetableBank::kFrames - 2);
    const float t = x - (float) frame;

    const auto load = [&](Cycle& target, int fromLevel) {
        const float* a = bank_->cycle(key.table, frame, fromLevel);
        const float* b = bank_->cycle(key.table, frame + 1, fromLevel);
        target.size = WavetableBank::size(fromLevel);
        for (int i = 0; i < target.size; ++i) target.data[(size_t) i + 1] = a[i] + t * (b[i] - a[i]);
        target.wrap();
    };

    if (key.warp == WarpA::off) { load(out, level); return; }

    float* y = work.shaped.data();
    Cycle& source = work.source;
    load(source, level);
    Complex* s = work.spectrum.data();
    bank_->fft().forward(source.data.data() + 1, s, n);
    const double reference = levelOf(s, n, key.audible);
    const auto step = (std::uint32_t) (kPhaseRange / n);

    switch (key.warp) {
        case WarpA::bend: {
            // The first half of the period shrinks from 50% to 5%, the second half stretches to fill the rest.
            const float d = 0.5f - 0.45f * key.amount;
            for (int i = 0; i < n; ++i) {
                const float p = (float) i / (float) n;
                y[i] = source.read(toPhase(p < d ? 0.5f * p / d : 0.5f + 0.5f * (p - d) / (1.0f - d)));
            }
            break;
        }
        case WarpA::sync: {
            // The copy runs up to 8x faster and restarts every period. Its level falls along the period, which keeps
            // energy at the note's own pitch even when the ratio is a whole number.
            const float octaves = 3.0f * std::pow(key.amount, 1.5f); // finer control near zero, where high partials move fast
            const float ratio = std::exp2(octaves), depth = 0.75f * smooth(2.0f * (ratio - 1.0f));
            const int sourceLevel = std::min(level + (int) octaves, WavetableBank::kLevels - 1);
            if (sourceLevel != level) load(source, sourceLevel);
            for (int i = 0; i < n; ++i) {
                const float p = (float) i / (float) n;
                y[i] = source.read(toPhase(p * ratio)) * (1.0f - depth * (0.5f - 0.5f * std::cos(kPi * p)));
            }
            break;
        }
        case WarpA::fold: {
            // Flat waveforms fold to a constant, so a sine of the same period is mixed in to keep the input moving.
            float peak = 1e-6f;
            for (int i = 1; i <= n; ++i) peak = std::max(peak, std::abs(source.data[(size_t) i]));
            const float drive = std::exp2(2.6f * key.amount), sine = 0.6f * smooth(1.5f * key.amount);
            for (int i = 0; i < n; ++i) {
                const float dry = source.data[(size_t) i + 1] / peak;
                y[i] = peak * triangleFold(drive * ((1.0f - sine) * dry + sine * std::sin(2.0f * kPi * (float) i / (float) n)));
            }
            break;
        }
        case WarpA::fm: case WarpA::off:
            for (int i = 0; i < n; ++i) y[i] = source.read((std::uint32_t) i * step);
            break;
    }

    bank_->fft().forward(y, s, n);
    s[0] = {0.0f, 0.0f};
    for (int h = 1; h <= n / 2; ++h) {
        const float weight = partialWeight(key.harmonics, h);
        s[h].re *= weight;
        s[h].im *= weight;
    }
    const auto gain = (float) std::min(reference / (levelOf(s, n, key.audible) + 1e-9), (double) kMaxMakeUp);
    for (int h = 1; h <= n / 2; ++h) { s[h].re *= gain; s[h].im *= gain; }
    out.size = n;
    bank_->fft().inverse(s, out.data.data() + 1, n);
    out.wrap();
}

// Phase follows the running integral of B, so B's waveform sets the frequency deviation and edges stay bounded.
void Oscillator::buildModulatorFrom(const Cycle& cycle, CycleWorkspace& work, Cycle& out) noexcept {
    const int n = cycle.size;
    Complex* s = work.spectrum.data();
    std::memcpy(work.shaped.data(), cycle.data.data() + 1, (size_t) n * sizeof(float));
    bank_->fft().forward(work.shaped.data(), s, n);
    const float scale = 1.41421356f * (float) kModulatorSize / (float) n; // a sine of the usual level becomes +-1
    s[0] = {0.0f, 0.0f};
    for (int h = 1; h <= kModulatorSize / 2; ++h) {
        const float w = partialWeight(modulatorLimit_, h) * scale / (float) h;
        s[h] = {s[h].im * w, -s[h].re * w};
    }
    out.size = kModulatorSize;
    bank_->fft().inverse(s, out.data.data() + 1, kModulatorSize);
    out.wrap();
    float slope = 0.0f;
    for (size_t i = 1; i <= (size_t) kModulatorSize; ++i) slope = std::max(slope, std::abs(out.data[i + 1] - out.data[i]));
    modulatorSlope_ = slope * (float) kModulatorSize;
}

void Oscillator::renderModulator(float* out, int n) noexcept {
    const Cycle& now = modulator_.cycles[(size_t) modulator_.current];
    const Cycle& before = modulator_.next();
    std::uint32_t phase = phase_[0];
    for (int i = 0; i < n; ++i, phase += increment_[0]) {
        out[i] = now.read(phase);
        if (modulator_.fade < 1.0f) {
            out[i] = modulator_.fade * out[i] + (1.0f - modulator_.fade) * before.read(phase);
            modulator_.fade = std::min(1.0f, modulator_.fade + fadeStep_);
        }
    }
}

void Oscillator::copyCycle(float* out, int n) const noexcept {
    const Cycle& cycle = player_.cycles[(size_t) player_.current];
    for (int i = 0; i < n; ++i) out[i] = cycle.read((std::uint32_t) (kPhaseRange * i / n));
}

void Oscillator::skip(int n) noexcept {
    for (size_t i = 0; i < kCopies; ++i) phase_[i] += increment_[i] * (std::uint32_t) n;
    left_ = leftTarget_;
    right_ = rightTarget_;
    player_.fade = std::min(1.0f, player_.fade + fadeStep_ * (float) n);
    fmDepth_ = fmDepthTarget_;
    fmGain_ = fmGainTarget_;
}

void Oscillator::render(float* left, float* right, int n, const float* fm) noexcept {
    const Cycle& now = player_.cycles[(size_t) player_.current];
    const Cycle& before = player_.next();
    const bool fading = player_.fade < 1.0f;

    std::array<std::uint32_t, kControlTick> offset;
    const bool modulated = fm != nullptr && (fmDepth_ > 0.0f || fmDepthTarget_ > 0.0f);
    if (modulated) {
        const float step = (fmDepthTarget_ - fmDepth_) / (float) n;
        for (int i = 0; i < n; ++i)
            offset[(size_t) i] = (std::uint32_t) (std::int64_t) ((double) (fm[i] * (fmDepth_ + step * (float) (i + 1))) * kPhaseRange);
    }
    fmDepth_ = fmDepthTarget_;

    std::array<float, kControlTick> mono, sumLeft{}, sumRight{};
    for (size_t c = 0; c < kCopies; ++c) {
        const std::uint32_t inc = increment_[c];
        std::uint32_t phase = phase_[c];
        phase_[c] += inc * (std::uint32_t) n;
        if (left_[c] == 0.0f && right_[c] == 0.0f && leftTarget_[c] == 0.0f && rightTarget_[c] == 0.0f) continue;

        if (modulated) for (int i = 0; i < n; ++i, phase += inc) mono[(size_t) i] = now.read(phase + offset[(size_t) i]);
        else for (int i = 0; i < n; ++i, phase += inc) mono[(size_t) i] = now.read(phase);
        if (fading) {
            phase = phase_[c] - inc * (std::uint32_t) n;
            for (int i = 0; i < n; ++i, phase += inc) {
                const float w = std::min(1.0f, player_.fade + fadeStep_ * (float) i);
                const float old = before.read(modulated ? phase + offset[(size_t) i] : phase);
                mono[(size_t) i] = old + w * (mono[(size_t) i] - old);
            }
        }
        const float dl = (leftTarget_[c] - left_[c]) / (float) n, dr = (rightTarget_[c] - right_[c]) / (float) n;
        for (int i = 0; i < n; ++i) {
            sumLeft[(size_t) i] += mono[(size_t) i] * (left_[c] + dl * (float) (i + 1));
            sumRight[(size_t) i] += mono[(size_t) i] * (right_[c] + dr * (float) (i + 1));
        }
    }
    left_ = leftTarget_;
    right_ = rightTarget_;
    if (fading) player_.fade = std::min(1.0f, player_.fade + fadeStep_ * (float) n);

    // FM can park the carrier on one side of zero; the offset is inaudible but would cost headroom and thump.
    if (modulated || std::abs(offsetLeft_) + std::abs(offsetRight_) > 1e-6f) {
        const float follow = modulated ? 1.0f : 0.0f;
        for (size_t i = 0; i < (size_t) n; ++i) {
            offsetLeft_ += offsetRate_ * (follow * sumLeft[i] - offsetLeft_);
            offsetRight_ += offsetRate_ * (follow * sumRight[i] - offsetRight_);
            sumLeft[i] -= offsetLeft_;
            sumRight[i] -= offsetRight_;
        }
    } else {
        offsetLeft_ = offsetRight_ = 0.0f;
    }
    const float gainStep = (fmGainTarget_ - fmGain_) / (float) n;
    for (int i = 0; i < n; ++i) {
        const float g = fmGain_ + gainStep * (float) (i + 1);
        left[i] += g * sumLeft[(size_t) i];
        right[i] += g * sumRight[(size_t) i];
    }
    fmGain_ = fmGainTarget_;
}

} // namespace ssv4
