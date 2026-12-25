#include "PatchState.h"
#include "Oscillator.h"
#include <cmath>

namespace ssv4 {

namespace {

float toEngineUnits(ParamId id, float value) {
    const auto& p = info(id);
    if (id == ParamId::filter_cutoff) return std::log2(value);
    if (p.offAtMin) return ParamCodec::toGain(id, value);
    return p.unit == Unit::percent ? value / 100.0f : value;
}

// Stepped values switch at once, and times only set speeds, so neither needs smoothing.
constexpr bool isSmoothed(const ParamInfo& p) {
    return p.curve != Curve::choice && p.curve != Curve::integer && p.unit != Unit::milliseconds;
}

} // namespace

PatchState::PatchState() {
    for (const auto& p : kParams) {
        raw_[(std::size_t) p.param] = p.def;
        target_[p.param] = toEngineUnits(p.param, p.def);
    }
    snap();
    prepare(88200.0);
}

void PatchState::prepare(double oversampledRate) { ease_ = 1.0f - std::exp(-(float) kControlTick / (0.008f * (float) oversampledRate)); }

void PatchState::set(ParamId id, float value) noexcept {
    value = ParamCodec::clamp(id, value);
    if (value == raw_[(std::size_t) id]) return;
    raw_[(std::size_t) id] = value;
    target_[id] = toEngineUnits(id, value);
}

void PatchState::snapVoiceParams() noexcept {
    for (int i = 0; i < (int) ParamId::delay_time; ++i) current_[(ParamId) i] = target_[(ParamId) i];
}

void PatchState::advance() noexcept {
    for (const auto& p : kParams) {
        float& x = current_[p.param];
        const float goal = target_[p.param];
        if (x == goal) continue;
        x += ease_ * (goal - x);
        if (!isSmoothed(p) || std::abs(goal - x) <= 1e-5f * (1.0f + std::abs(goal))) x = goal;
    }
}

} // namespace ssv4
