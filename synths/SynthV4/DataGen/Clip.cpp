#include "Clip.h"
#include "SynthEngine.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace ssv4::datagen {

namespace {

using P = ParamId;

std::uint64_t mix(std::uint64_t z) {
    z += 0x9e3779b97f4a7c15u;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
    return z ^ (z >> 31);
}

double loudestWindow(const std::vector<float>& x) {
    constexpr auto window = (std::size_t) (kLoudWindow * kSampleRate);
    std::vector<double> sum(x.size() + 1);
    for (std::size_t i = 0; i < x.size(); ++i) sum[i + 1] = sum[i] + (double) x[i] * x[i];
    if (!std::isfinite(sum.back())) return sum.back();
    double top = 0;
    for (std::size_t i = window; i < sum.size(); ++i) top = std::max(top, sum[i] - sum[i - window]);
    return 10 * std::log10(top / (double) window + 1e-20);
}

} // namespace

#if defined(__SSE__) || defined(_M_X64)
NoDenormals::NoDenormals() : before_(_mm_getcsr()) { _mm_setcsr((unsigned) before_ | 0x8040u); }
NoDenormals::~NoDenormals() { _mm_setcsr((unsigned) before_); }
#elif defined(__aarch64__)
NoDenormals::NoDenormals() {
    __asm__ volatile("mrs %0, fpcr" : "=r"(before_));
    __asm__ volatile("msr fpcr, %0" : : "r"(before_ | (std::uint64_t) 1 << 24));
}
NoDenormals::~NoDenormals() { __asm__ volatile("msr fpcr, %0" : : "r"(before_)); }
#else
#error "NoDenormals needs SSE or 64-bit ARM"
#endif

std::uint64_t clipSeed(std::uint64_t masterSeed, std::uint64_t index) { return mix(mix(masterSeed) + index); }

Candidate drawCandidate(Character character, Rng& rng) {
    Candidate c{draw(character, rng), 0, 0};
    c.note = kLowestNote + (int) (rng.next() * (float) (kHighestNote - kLowestNote + 1));
    c.duration = kShortestNote + rng.next() * (kLongestNote - kShortestNote);
    return c;
}

double fundamental(const Candidate& c) {
    return 440 * std::exp2((c.note + (double) c.patch[(std::size_t) P::osc_a_coarse] + (double) c.patch[(std::size_t) P::osc_a_fine] / 100 - 69) / 12);
}

ClipMaker::ClipMaker() : engine_(std::make_unique<SynthEngine>()) {
    engine_->prepare(kSampleRate, kClipSamples);
    const auto total = (std::size_t) (kClipSamples + engine_->latencySamples());
    left_.resize(total);
    right_.resize(total);
    mono_.resize((std::size_t) kClipSamples);
}

ClipMaker::~ClipMaker() = default;

double ClipMaker::play(const Candidate& c, std::uint32_t noteSeed) {
    const NoDenormals noDenormals;
    for (std::size_t i = 0; i < c.patch.size(); ++i) engine_->setParam((P) i, c.patch[i]);
    engine_->reset(noteSeed); // after the parameters, so that none of them is still moving
    const int held = (int) std::lround((double) c.duration * kSampleRate);
    engine_->midi(0x90, (std::uint8_t) c.note, kVelocity);
    engine_->render(left_.data(), right_.data(), held);
    engine_->midi(0x80, (std::uint8_t) c.note, 0);
    engine_->render(left_.data() + held, right_.data() + held, (int) left_.size() - held);
    const auto latency = (std::size_t) engine_->latencySamples();
    for (std::size_t i = 0; i < mono_.size(); ++i) mono_[i] = 0.5f * (left_[latency + i] + right_[latency + i]);
    return loudestWindow(mono_);
}

// The first change that makes the sound audible is the reason it was silent.
Cause ClipMaker::causeOf(Candidate c, std::uint32_t noteSeed) {
    const auto at = [&](P id) -> float& { return c.patch[(std::size_t) id]; };
    const auto heard = [&] { return play(c, noteSeed) >= kSilentDb; };
    const auto original = c.patch;
    at(P::env1_attack) = info(P::env1_attack).min;
    if (heard()) return Cause::slowAttack;
    c.patch = original;
    at(P::filter_type) = (float) (int) FilterType::off;
    if (heard()) return Cause::filter;
    c.patch = original;
    bool modulated = false;
    for (const auto& [target, amount] : {std::pair{P::env2_target, P::env2_amount}, {P::lfo1_target, P::lfo1_amount}, {P::lfo2_target, P::lfo2_amount}})
        if ((ModTarget) (int) at(target) == ModTarget::level && at(amount) != 0) { at(amount) = 0; modulated = true; }
    return modulated && heard() ? Cause::levelModulation : Cause::other;
}

Sound ClipMaker::written(double level, int channels) const {
    Sound sound{{}, 1.0f, (float) level};
    const float* const shifted[] = {left_.data() + engine_->latencySamples(), right_.data() + engine_->latencySamples()};
    const float* const sources[] = {channels == 1 ? mono_.data() : shifted[0], shifted[1]};
    float peak = 0;
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < kClipSamples; ++i) peak = std::max(peak, std::abs(sources[ch][i]));
    if (peak > 1e-9f) sound.gain = (float) (std::pow(10.0, kPeakDb / 20) / (double) peak);
    sound.audio.reserve((std::size_t) (channels * kClipSamples));
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < kClipSamples; ++i) sound.audio.push_back((std::int16_t) std::lround((double) sources[ch][i] * (double) sound.gain * 32768.0));
    return sound;
}

Sound ClipMaker::render(const Candidate& c, std::uint32_t noteSeed, int channels) {
    const double level = play(c, noteSeed);
    if (!std::isfinite(level)) throw std::runtime_error("motor sonlu olmayan ses uretti");
    return written(level, channels);
}

Clip ClipMaker::make(std::uint64_t masterSeed, std::uint64_t index, Character character, int channels) {
    Clip clip{};
    auto& label = clip.label;
    label.seed = clipSeed(masterSeed, index);
    label.noteSeed = (std::uint32_t) (mix(label.seed) >> 33);
    Rng rng(label.seed);
    Candidate c;
    for (std::uint32_t attempt = 0;; ++attempt) {
        if (attempt == kMaxCandidates) throw std::runtime_error("klip " + std::to_string(index) + ": " + std::to_string(kMaxCandidates) + " adayin hepsi elendi");
        c = drawCandidate(character, rng);
        label.rejected = attempt;
        if (character == Character::dataGen && fundamental(c) < kLowestHz) {
            clip.rejects.push_back({label.seed, attempt, (std::uint32_t) Cause::tooLow, c.note, c.duration, std::numeric_limits<float>::quiet_NaN(), c.patch});
            continue;
        }
        const double level = play(c, label.noteSeed);
        if (!std::isfinite(level)) throw std::runtime_error("klip " + std::to_string(index) + ": motor sonlu olmayan ses uretti");
        label.level = (float) level;
        if (level >= kSilentDb) break;
        clip.rejects.push_back({label.seed, attempt, (std::uint32_t) causeOf(c, label.noteSeed), c.note, c.duration, (float) level, c.patch});
    }

    label.note = c.note;
    label.duration = c.duration;
    label.values = c.patch;
    std::size_t choice = 0;
    for (std::size_t i = 0; i < c.patch.size(); ++i) {
        label.knobs[i] = ParamCodec::toNorm((P) i, c.patch[i]);
        if (kParams[i].curve == Curve::choice) label.choices[choice++] = (std::int32_t) c.patch[i];
    }

    auto sound = written(label.level, channels);
    label.gain = sound.gain;
    clip.audio = std::move(sound.audio);
    return clip;
}

} // namespace ssv4::datagen
