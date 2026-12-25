#include "SynthEngine.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

namespace {
constexpr float kVoiceGain = 0.5f;                            // headroom for chords
constexpr float kVibratoHz = 5.5f, kVibratoSemitones = 0.5f;  // mod wheel fully up
}

void SynthEngine::prepare(double sampleRate, int) {
    const double rate = sampleRate * kOversampling;
    patch_.prepare(rate);
    context_.prepare(sampleRate);
    voices_.prepare(sampleRate);
    decimator_.prepare();
    controllerEase_ = 1.0f - std::exp(-(float) kControlTick / (0.003f * (float) rate));
    vibratoStep_ = kVibratoHz * (float) kControlTick / (float) rate;
    reset();
}

void SynthEngine::reset() noexcept {
    patch_.snap();
    voices_.reset();
    decimator_.reset();
    numEvents_ = position_ = 0;
    outLeft_.fill(0.0f);
    outRight_.fill(0.0f);
    bend_ = bendNow_ = wheel_ = wheelNow_ = vibratoPhase_ = 0.0f;
}

void SynthEngine::midi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept {
    if (status < 0x80 || status >= 0xF0) return;
    if (numEvents_ == (int) events_.size()) applyEvents(); // a flood keeps its order and loses only sub-tick timing
    events_[(size_t) numEvents_++] = {status, (std::uint8_t) (data1 & 127), (std::uint8_t) (data2 & 127), (std::uint8_t) position_};
}

void SynthEngine::applyEvents() noexcept {
    for (int i = 0; i < numEvents_; ++i) apply(events_[(size_t) i]);
    numEvents_ = 0;
}

void SynthEngine::apply(const Event& e) noexcept {
    switch (e.status & 0xF0) {
        case 0x90:
            if (e.data2 > 0) voices_.noteOn(e.data1, (float) e.data2 / 127.0f, e.offset * kOversampling);
            else voices_.noteOff(e.data1);
            break;
        case 0x80: voices_.noteOff(e.data1); break;
        case 0xE0: {
            const int v = (e.data2 << 7 | e.data1) - 8192;
            bend_ = (float) v / (v > 0 ? 8191.0f : 8192.0f);
            break;
        }
        case 0xB0:
            switch (e.data1) {
                case 1: wheel_ = (float) e.data2 / 127.0f; break;
                case 64: voices_.setPedal(e.data2 >= 64); break;
                case 120: voices_.silenceAll(); break;
                case 121: bend_ = wheel_ = 0.0f; voices_.setPedal(false); break;
                case 123: voices_.releaseAll(); break;
                default: break;
            }
            break;
        default: break;
    }
}

void SynthEngine::renderTick() noexcept {
    using P = ParamId;
    if (voices_.idle()) {
        patch_.snapVoiceParams();
        bendNow_ = bend_;
        wheelNow_ = wheel_;
    }
    patch_.advance();
    applyEvents();

    const auto& p = patch_.values();
    bendNow_ += controllerEase_ * (bend_ - bendNow_);
    wheelNow_ += controllerEase_ * (wheel_ - wheelNow_);
    vibratoPhase_ += vibratoStep_;
    if (vibratoPhase_ >= 1.0f) vibratoPhase_ -= 1.0f;
    context_.pitch = p[P::master_tune] * 0.01f + bendNow_ * p[P::bend_range] + kVibratoSemitones * wheelNow_ * std::sin(6.2831853f * vibratoPhase_);

    std::array<float, kControlTick> left{}, right{};
    voices_.render(left.data(), right.data(), p, context_);
    decimator_.process(left.data(), right.data(), outLeft_.data(), outRight_.data(), kTick);

    const float gain = kVoiceGain * p[P::master_volume];
    for (size_t i = 0; i < (size_t) kTick; ++i) {
        outLeft_[i] *= gain;
        outRight_[i] *= gain;
    }
}

void SynthEngine::render(float* left, float* right, int numSamples) noexcept {
    while (numSamples > 0) {
        const int n = std::min(numSamples, kTick - position_);
        std::copy_n(outLeft_.data() + position_, n, left);
        std::copy_n(outRight_.data() + position_, n, right);
        left += n;
        right += n;
        numSamples -= n;
        position_ += n;
        if (position_ == kTick) {
            renderTick();
            position_ = 0;
        }
    }
}

} // namespace ssv4
