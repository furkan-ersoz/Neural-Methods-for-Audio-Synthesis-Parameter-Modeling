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
    delay_.prepare(sampleRate);
    reverb_.prepare(sampleRate);
    limiter_.prepare(sampleRate);
    cutStep_ = (float) (1.0 / (0.004 * sampleRate));
    uiInterval_ = std::max(1, (int) (sampleRate / (60.0 * kTick)));
    controllerEase_ = 1.0f - std::exp(-(float) kControlTick / (0.003f * (float) rate));
    vibratoStep_ = kVibratoHz * (float) kControlTick / (float) rate;
    reset();
}

void SynthEngine::reset(std::uint32_t noteSeed) noexcept {
    patch_.snap();
    volumeNow_ = patch_.values()[ParamId::master_volume];
    voices_.reset(noteSeed);
    decimator_.reset();
    delay_.reset();
    reverb_.reset();
    limiter_.reset();
    cutting_ = false;
    scope_.fill(0.0f);
    scopeAt_ = uiTicks_ = 0;
    voicePeak_ = delayPeak_ = reverbPeak_ = outputPeak_ = 0.0f;
    limiterGain_ = 1.0f;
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
                case 120: voices_.silenceAll(); cut_ = 1.0f; cutting_ = true; break;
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

    float* const left1 = outLeft_.data();
    float* const right1 = outRight_.data();
    const auto peakOf = [&] {
        float top = 0.0f;
        for (size_t i = 0; i < (size_t) kTick; ++i) top = std::max({top, std::abs(left1[i]), std::abs(right1[i])});
        return top;
    };
    for (size_t i = 0; i < (size_t) kTick; ++i) {
        left1[i] *= kVoiceGain;
        right1[i] *= kVoiceGain;
    }
    const bool watched = uiEnabled_.load(std::memory_order_relaxed);
    if (watched) voicePeak_ = std::max(voicePeak_, peakOf());

    delay_.process(left1, right1, kTick, p[P::delay_time], p[P::delay_feedback], p[P::delay_mix]);
    reverb_.process(left1, right1, kTick, p[P::reverb_decay], p[P::reverb_tone], p[P::reverb_mix]);

    const float volume = p[P::master_volume];
    for (size_t i = 0; i < (size_t) kTick; ++i) {
        float g = volumeNow_ + (volume - volumeNow_) * (float) (i + 1) / (float) kTick;
        if (cutting_) {
            cut_ -= cutStep_;
            if (cut_ <= -0.5f) { // the extra 2 ms let the voices' own fade leave the decimator
                cutting_ = false;
                delay_.reset();
                reverb_.reset();
                for (size_t k = i; k < (size_t) kTick; ++k) left1[k] = right1[k] = 0.0f;
            }
            const float c = std::max(0.0f, cut_);
            g *= c * c * (3.0f - 2.0f * c);
        }
        left1[i] *= g;
        right1[i] *= g;
    }
    volumeNow_ = volume;
    limiter_.process(left1, right1, kTick);

    if (!watched) return;
    delayPeak_ = std::max(delayPeak_, delay_.wetPeak());
    reverbPeak_ = std::max(reverbPeak_, reverb_.wetPeak());
    outputPeak_ = std::max(outputPeak_, peakOf());
    limiterGain_ = std::min(limiterGain_, limiter_.gain());
    for (size_t i = 0; i < (size_t) kTick; ++i) scope_[(size_t) scopeAt_ + i] = 0.5f * (left1[i] + right1[i]);
    scopeAt_ = (scopeAt_ + kTick) % UiState::kScope;
    if (++uiTicks_ >= uiInterval_) updateUi();
}

void SynthEngine::updateUi() noexcept {
    UiState& s = ui_.back();
    const Voice* voice = voices_.newest();
    s.playing = voice != nullptr;
    s.voices = voices_.sounding();
    s.held = {};
    for (int note = 0; note < 128; ++note)
        if (voices_.isHeld(note)) s.held[(size_t) (note >> 5)] |= 1u << (note & 31);
    if (voice != nullptr) {
        s.voice = voice->live();
        voice->sources().oscillatorA().copyCycle(s.waveA.data(), UiState::kCycle);
        voice->sources().oscillatorB().copyCycle(s.waveB.data(), UiState::kCycle);
    }
    std::rotate_copy(scope_.begin(), scope_.begin() + scopeAt_, scope_.end(), s.scope.begin());
    s.voicePeak = voicePeak_;
    s.delayPeak = delayPeak_;
    s.reverbPeak = reverbPeak_;
    s.outputPeak = outputPeak_;
    s.limiterGain = limiterGain_;
    ui_.publish();
    uiTicks_ = 0;
    voicePeak_ = delayPeak_ = reverbPeak_ = outputPeak_ = 0.0f;
    limiterGain_ = 1.0f;
}

double SynthEngine::tailSeconds() const noexcept {
    using P = ParamId;
    double tail = 0.0;
    if (param(P::delay_mix) > 0.0f) {
        const double feedback = param(P::delay_feedback) / 100.0, time = param(P::delay_time) / 1000.0;
        tail += time * (1.0 + (feedback > 0.001 ? std::log(0.001) / std::log(feedback) : 0.0));
    }
    if (param(P::reverb_mix) > 0.0f) tail += param(P::reverb_decay);
    return tail + 0.01;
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
