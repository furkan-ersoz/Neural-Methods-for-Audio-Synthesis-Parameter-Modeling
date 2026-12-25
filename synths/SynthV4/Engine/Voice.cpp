#include "Voice.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

// Oscillator B's warp list is A's without FM, so one enum can serve both.
static_assert((int) WarpB::bend == (int) WarpA::bend && (int) WarpB::sync == (int) WarpA::sync && (int) WarpB::fold == (int) WarpA::fold);

void Voice::prepare(double sampleRate) {
    const double rate = sampleRate * kOversampling;
    sources_.prepare(sampleRate, WavetableBank::shared());
    filter_.prepare(rate);
    env1_.prepare(rate);
    env2_.prepare(rate);
    lfo1_.prepare(rate);
    lfo2_.prepare(rate);
    fadeStep_ = (float) (1.0 / (0.004 * rate));
    active_ = false;
}

void Voice::start(int note, float velocity, std::uint32_t seed, int staggerTicks) noexcept {
    note_ = note;
    velocity_ = velocity;
    sources_.start(seed, staggerTicks);
    filter_.reset();
    env1_.start();
    env2_.start();
    lfo1_.start(1);
    lfo2_.start(2);
    active_ = fresh_ = true;
    released_ = stolen_ = false;
    fade_ = 1.0f;
}

void Voice::release() noexcept {
    released_ = true;
    env1_.release();
    env2_.release();
}

void Voice::steal() noexcept { stolen_ = true; }

void Voice::render(float* left, float* right, int n, const PatchValues& p, VoiceContext& context) noexcept {
    using P = ParamId;
    env1_.control({p[P::env1_attack], p[P::env1_decay], p[P::env1_sustain], p[P::env1_release]});
    env2_.control({p[P::env2_attack], p[P::env2_decay], p[P::env2_sustain], p[P::env2_release]});
    live_.lfo1Phase = lfo1_.phase();
    live_.lfo2Phase = lfo2_.phase();
    live_.env2 = env2_.advance(n);
    live_.lfo1 = lfo1_.advance(p[P::lfo1_rate], p.choice<LfoShape>(P::lfo1_shape), n);
    live_.lfo2 = lfo2_.advance(p[P::lfo2_rate], p.choice<LfoShape>(P::lfo2_shape), n);

    std::array<float, kNumModTargets> sum{};
    float level = 1.0f;
    const auto route = [&](ParamId target, float amount, float value, float attenuation) {
        const auto t = p.choice<ModTarget>(target);
        if (t == ModTarget::level) level *= 1.0f - std::abs(amount) * attenuation;
        else sum[(size_t) t] += amount * value;
    };
    const float amount2 = p[P::env2_amount];
    route(P::env2_target, amount2, live_.env2, amount2 >= 0.0f ? 1.0f - live_.env2 : live_.env2);
    route(P::lfo1_target, p[P::lfo1_amount], live_.lfo1, 0.5f - 0.5f * live_.lfo1);
    route(P::lfo2_target, p[P::lfo2_amount], live_.lfo2, 0.5f - 0.5f * live_.lfo2);
    const auto mod = [&](ModTarget t) { return sum[(size_t) t]; };

    const float pitch = (float) note_ + context.pitch + kPitchDepth * mod(ModTarget::pitch);
    const auto hz = [pitch](float coarse, float cents) { return 440.0f * std::exp2((pitch + coarse + cents * 0.01f - 69.0f) / 12.0f); };
    SourceSettings s;
    s.a = {p.choice<Table>(P::osc_a_table), std::clamp(p[P::osc_a_position] + mod(ModTarget::oscAPosition), 0.0f, 1.0f),
           p.choice<WarpA>(P::osc_a_warp_type), std::clamp(p[P::osc_a_warp_amt] + mod(ModTarget::oscAWarp), 0.0f, 1.0f),
           hz(p[P::osc_a_coarse], p[P::osc_a_fine]), p[P::osc_a_unison]};
    s.b = {p.choice<Table>(P::osc_b_table), std::clamp(p[P::osc_b_position] + mod(ModTarget::oscBPosition), 0.0f, 1.0f),
           p.choice<WarpA>(P::osc_b_warp_type), p[P::osc_b_warp_amt], hz(p[P::osc_b_coarse], p[P::osc_b_fine]), p[P::osc_b_unison]};
    s.gainA = p[P::osc_a_level];
    s.gainB = p[P::osc_b_level];
    s.gainNoise = p[P::noise_level];
    s.noise = context.colors.at(p[P::noise_color]);

    FilterSettings f;
    f.type = p.choice<FilterType>(P::filter_type);
    f.cutoff = std::exp2(std::clamp(p[P::filter_cutoff] + p[P::filter_keytrack] * (float) (note_ - 60) / 12.0f + kCutoffDepth * mod(ModTarget::cutoff), 4.3219281f, 14.2877122f));
    f.resonance = p[P::filter_resonance];
    f.drive = p[P::filter_drive];

    std::array<float, kControlTick> l, r, amp;
    sources_.control(s, context.workspace);
    sources_.render(l.data(), r.data(), n);
    filter_.control(f, fresh_);
    filter_.process(l.data(), r.data(), n);

    env1_.render(amp.data(), n);
    const float goal = level * std::pow(velocity_, 2.0f * p[P::velocity_amount]);
    if (fresh_) gain_ = goal;
    const float step = (goal - gain_) / (float) n;
    for (size_t i = 0; i < (size_t) n; ++i) {
        float g = amp[i] * (gain_ + step * (float) (i + 1));
        if (stolen_) {
            fade_ = std::max(0.0f, fade_ - fadeStep_);
            g *= fade_ * fade_ * (3.0f - 2.0f * fade_);
        }
        left[i] += g * l[i];
        right[i] += g * r[i];
    }
    gain_ = goal;
    fresh_ = false;

    live_.positionA = s.a.position;
    live_.warpA = s.a.warpAmount;
    live_.positionB = s.b.position;
    live_.cutoff = f.cutoff;
    live_.resonance = f.resonance;
    live_.pitch = pitch;
    live_.env1 = env1_.value();
    live_.env1Stage = env1_.stage();
    live_.env2Stage = env2_.stage();
    live_.level = level;
    if (!env1_.active() || fade_ <= 0.0f) active_ = false;
}

} // namespace ssv4
