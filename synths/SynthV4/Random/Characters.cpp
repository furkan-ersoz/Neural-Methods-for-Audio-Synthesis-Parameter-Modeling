#include "Characters.h"
#include "Loudness.h"
#include "SynthEngine.h"

namespace ssv4 {

namespace {

using P = ParamId;
using S = Spread;
using T = ModTarget;

template <class Enum> std::pair<float, float> is(Enum value, float weight) { return {(float) (int) value, weight}; }

Rule whole(ParamId id) {
    const auto& p = info(id);
    if (p.curve != Curve::choice) return {id, S::knob, p.min, p.max};
    Rule r{id};
    for (int i = 0; i < p.numChoices; ++i) r.choices.push_back({(float) i, 1.0f});
    return r;
}

std::vector<Rule> wholeRange(ParamId first, ParamId last) {
    std::vector<Rule> v;
    for (int i = (int) first; i <= (int) last; ++i) v.push_back(whole((ParamId) i));
    return v;
}

std::vector<Group> makeDataGen() {
    const std::vector<std::pair<float, float>> targets{is(T::pitch, 1), is(T::oscAPosition, 1), is(T::oscAWarp, 1), is(T::oscBPosition, 1), is(T::cutoff, 1), is(T::level, 1)};
    const auto lfo = [&](P rate, P shape, P amount, P target) {
        return Group{0.5f, {{rate, S::knob, 0.25f, 20}, whole(shape), {amount, S::knob, 1, 100}, {target, S::knob, 0, 0, targets}}}; // at least one turn in a 4 s clip
    };
    // A is always on: a lone B would sound the same as a lone A with other labels.
    auto oscA = wholeRange(P::osc_a_table, P::osc_a_level), oscB = wholeRange(P::osc_b_table, P::osc_b_level);
    oscA.back() = {P::osc_a_level, S::knob, -24, 0};
    oscB.back() = {P::osc_b_level, S::knob, -24, 0};
    return {{1.0f, oscA},
            {0.5f, oscB},
            {0.3f, {whole(P::noise_color), {P::noise_level, S::knob, -40, -6}}},
            {1.0f, wholeRange(P::filter_type, P::filter_keytrack)},
            {1.0f, {{P::env1_attack, S::knob, 1, 3000}, whole(P::env1_decay), whole(P::env1_sustain), whole(P::env1_release)}}, // a slower one would hardly be heard in a 4 s clip
            {0.5f, {whole(P::env2_attack), whole(P::env2_decay), whole(P::env2_sustain), whole(P::env2_release), {P::env2_target, S::knob, 0, 0, targets}, whole(P::env2_amount)}},
            lfo(P::lfo1_rate, P::lfo1_shape, P::lfo1_amount, P::lfo1_target),
            lfo(P::lfo2_rate, P::lfo2_shape, P::lfo2_amount, P::lfo2_target),
            {0.3f, {whole(P::delay_time), whole(P::delay_feedback), {P::delay_mix, S::knob, 5, 100}}},
            {0.3f, {whole(P::reverb_decay), whole(P::reverb_tone), {P::reverb_mix, S::knob, 5, 100}}}};
}

std::vector<Group> makeBass() {
    return {
        {1.0f, {{P::osc_a_table, S::knob, 0, 0, {is(Table::basic, 5), is(Table::pwm, 2), is(Table::harmonic, 1), is(Table::digital, 1), is(Table::organ, 0.5f)}},
                {P::osc_a_position, S::linear, 0, 60},
                {P::osc_a_level, S::linear, -9, -5},
                {P::filter_type, S::knob, 0, 0, {is(FilterType::lp24, 6), is(FilterType::lp12, 4)}},
                {P::filter_cutoff, S::log, 180, 2500},
                {P::filter_resonance, S::bell, 0, 55},
                {P::filter_drive, S::linear, 0, 12},
                {P::filter_keytrack, S::linear, 0, 50},
                {P::env1_attack, S::log, 1, 12},
                {P::env1_decay, S::log, 200, 1500},
                {P::env1_sustain, S::linear, 25, 95},
                {P::env1_release, S::log, 40, 250}}},
        {0.45f, {{P::osc_a_warp_type, S::knob, 0, 0, {is(WarpA::fold, 2), is(WarpA::fm, 2), is(WarpA::sync, 1), is(WarpA::bend, 1)}}, {P::osc_a_warp_amt, S::bell, 5, 55}}},
        {0.35f, {{P::osc_a_unison, S::log, 3, 18}}},
        {0.65f, {{P::osc_b_table, S::knob, 0, 0, {is(Table::basic, 4), is(Table::pwm, 2), is(Table::harmonic, 1)}},
                 {P::osc_b_position, S::linear, 0, 60},
                 {P::osc_b_coarse, S::knob, 0, 0, {{-12.0f, 5.0f}, {0.0f, 3.0f}}},
                 {P::osc_b_fine, S::bell, -14, 14},
                 {P::osc_b_level, S::linear, -18, -7}}},
        {0.1f, {{P::noise_color, S::linear, 0, 60}, {P::noise_level, S::linear, -42, -26}}},
        {0.75f, {{P::env2_attack, S::log, 1, 10},
                 {P::env2_decay, S::log, 60, 700},
                 {P::env2_sustain, S::linear, 0, 40},
                 {P::env2_release, S::log, 60, 300},
                 {P::env2_target, S::knob, 0, 0, {is(T::cutoff, 6), is(T::oscAWarp, 3), is(T::oscAPosition, 1)}},
                 {P::env2_amount, S::linear, 15, 60}}},
        {0.2f, {{P::lfo1_rate, S::log, 0.2f, 6}, {P::lfo1_shape, S::knob, 0, 0, {is(LfoShape::sine, 3), is(LfoShape::triangle, 2), is(LfoShape::square, 1)}},
                {P::lfo1_amount, S::linear, 8, 25}, {P::lfo1_target, S::knob, 0, 0, {is(T::cutoff, 3), is(T::oscAPosition, 1)}}}},
    };
}

std::vector<Group> makeLead() {
    return {
        {1.0f, {{P::osc_a_table, S::knob, 0, 0, {is(Table::basic, 4), is(Table::pwm, 2), is(Table::digital, 2), is(Table::vocal, 1), is(Table::formant, 1), is(Table::harmonic, 1)}},
                {P::osc_a_position, S::linear, 10, 90},
                {P::osc_a_level, S::linear, -14, -10},
                {P::filter_type, S::knob, 0, 0, {is(FilterType::lp12, 6), is(FilterType::lp24, 3)}},
                {P::filter_cutoff, S::log, 2000, 14000},
                {P::filter_resonance, S::bell, 0, 45},
                {P::filter_drive, S::linear, 0, 9},
                {P::filter_keytrack, S::linear, 20, 70},
                {P::env1_attack, S::log, 1, 40},
                {P::env1_decay, S::log, 250, 1200},
                {P::env1_sustain, S::linear, 60, 100},
                {P::env1_release, S::log, 80, 600}}},
        {0.4f, {{P::osc_a_warp_type, S::knob, 0, 0, {is(WarpA::sync, 3), is(WarpA::bend, 1), is(WarpA::fold, 1), is(WarpA::fm, 1)}}, {P::osc_a_warp_amt, S::bell, 5, 60}}},
        {0.65f, {{P::osc_a_unison, S::log, 4, 25}}},
        {0.6f, {{P::osc_b_table, S::knob, 0, 0, {is(Table::basic, 4), is(Table::pwm, 2), is(Table::digital, 1), is(Table::organ, 1)}},
                {P::osc_b_position, S::linear, 10, 90},
                {P::osc_b_coarse, S::knob, 0, 0, {{0.0f, 4.0f}, {-12.0f, 3.0f}, {12.0f, 2.0f}, {7.0f, 1.0f}}},
                {P::osc_b_fine, S::bell, -15, 15},
                {P::osc_b_level, S::linear, -24, -12}}},
        {0.45f, {{P::env2_attack, S::log, 1, 60},
                 {P::env2_decay, S::log, 150, 1000},
                 {P::env2_sustain, S::linear, 0, 50},
                 {P::env2_release, S::log, 100, 400},
                 {P::env2_target, S::knob, 0, 0, {is(T::cutoff, 3), is(T::oscAWarp, 3), is(T::oscAPosition, 2)}},
                 {P::env2_amount, S::linear, 12, 50}}},
        {0.6f, {{P::lfo1_rate, S::linear, 4.5f, 6.5f}, {P::lfo1_amount, S::log, 0.3f, 1}, {P::lfo1_target, S::knob, 0, 0, {is(T::pitch, 1)}}}}, // vibrato
        {0.25f, {{P::lfo2_rate, S::log, 0.2f, 3}, {P::lfo2_shape, S::knob, 0, 0, {is(LfoShape::sine, 1), is(LfoShape::triangle, 2)}},
                 {P::lfo2_amount, S::linear, 8, 30}, {P::lfo2_target, S::knob, 0, 0, {is(T::oscAPosition, 2), is(T::cutoff, 1)}}}},
        {0.55f, {{P::delay_time, S::log, 180, 600}, {P::delay_feedback, S::linear, 15, 45}, {P::delay_mix, S::linear, 8, 26}}},
        {0.65f, {{P::reverb_decay, S::log, 1, 3.5f}, {P::reverb_tone, S::log, 4000, 12000}, {P::reverb_mix, S::linear, 8, 26}}},
    };
}

std::vector<Group> makePad() {
    return {
        {1.0f, {{P::osc_a_table, S::knob, 0, 0, {is(Table::basic, 3), is(Table::pwm, 2), is(Table::harmonic, 2), is(Table::formant, 2), is(Table::vocal, 2), is(Table::organ, 1), is(Table::metallic, 0.5f)}},
                {P::osc_a_position, S::linear, 10, 80},
                {P::osc_a_level, S::linear, -19, -14},
                {P::filter_type, S::knob, 0, 0, {is(FilterType::lp12, 5), is(FilterType::lp24, 3), is(FilterType::bp12, 1)}},
                {P::filter_cutoff, S::log, 500, 6000},
                {P::filter_resonance, S::bell, 0, 30},
                {P::filter_keytrack, S::linear, 0, 50},
                {P::env1_attack, S::log, 200, 2000},
                {P::env1_decay, S::log, 800, 4000},
                {P::env1_sustain, S::linear, 70, 100},
                {P::env1_release, S::log, 800, 5000}}},
        {0.85f, {{P::osc_a_unison, S::log, 6, 26}}},
        {0.85f, {{P::osc_b_table, S::knob, 0, 0, {is(Table::basic, 4), is(Table::organ, 2), is(Table::formant, 1), is(Table::harmonic, 1), is(Table::vocal, 1)}},
                 {P::osc_b_position, S::linear, 10, 80},
                 {P::osc_b_coarse, S::knob, 0, 0, {{0.0f, 3.0f}, {-12.0f, 3.0f}, {12.0f, 3.0f}, {7.0f, 1.0f}}},
                 {P::osc_b_fine, S::bell, -10, 10},
                 {P::osc_b_unison, S::log, 5, 22},
                 {P::osc_b_level, S::linear, -27, -17}}},
        {0.25f, {{P::noise_color, S::linear, 30, 80}, {P::noise_level, S::linear, -48, -34}}},
        {0.4f, {{P::env2_attack, S::log, 300, 4000},
                {P::env2_decay, S::log, 800, 5000},
                {P::env2_sustain, S::linear, 20, 80},
                {P::env2_release, S::log, 800, 4000},
                {P::env2_target, S::knob, 0, 0, {is(T::cutoff, 3), is(T::oscAPosition, 2)}},
                {P::env2_amount, S::linear, 12, 45}}},
        {0.75f, {{P::lfo1_rate, S::log, 0.1f, 0.8f}, {P::lfo1_shape, S::knob, 0, 0, {is(LfoShape::sine, 2), is(LfoShape::triangle, 1)}},
                 {P::lfo1_amount, S::linear, 12, 38}, {P::lfo1_target, S::knob, 0, 0, {is(T::cutoff, 1), is(T::oscAPosition, 1)}}}},
        {0.45f, {{P::lfo2_rate, S::log, 0.1f, 1.2f}, {P::lfo2_shape, S::knob, 0, 0, {is(LfoShape::sine, 1), is(LfoShape::triangle, 1)}},
                 {P::lfo2_amount, S::linear, 12, 38}, {P::lfo2_target, S::knob, 0, 0, {is(T::oscBPosition, 2), is(T::cutoff, 1)}}}},
        {0.3f, {{P::delay_time, S::log, 300, 900}, {P::delay_feedback, S::linear, 25, 55}, {P::delay_mix, S::linear, 10, 28}}},
        {0.95f, {{P::reverb_decay, S::log, 2.5f, 8}, {P::reverb_tone, S::log, 3000, 10000}, {P::reverb_mix, S::linear, 20, 48}}},
    };
}

float value(const Rule& r, Rng& rng) {
    const float u = rng.next();
    if (!r.choices.empty()) {
        float sum = 0;
        for (const auto& c : r.choices) sum += c.second;
        float at = u * sum;
        for (const auto& c : r.choices) if ((at -= c.second) < 0) return c.first;
        return r.choices.back().first;
    }
    if (info(r.id).curve == Curve::integer) return std::min(r.high, std::floor(r.low + u * (r.high - r.low + 1)));
    const float low = ParamCodec::toNorm(r.id, r.low), high = ParamCodec::toNorm(r.id, r.high);
    float v = 0;
    switch (r.spread) {
        case S::knob: v = ParamCodec::toValue(r.id, low + u * (high - low)); break;
        case S::linear: v = r.low + u * (r.high - r.low); break;
        case S::log: v = r.low * std::pow(r.high / r.low, u); break;
        case S::bell: v = ParamCodec::toValue(r.id, low + (u + rng.next() + rng.next()) / 3 * (high - low)); break;
    }
    return std::clamp(v, r.low, r.high);
}

float& at(Patch& p, ParamId id) { return p[(std::size_t) id]; }

// A modulation that points at something switched off would do nothing, so it moves to something that can be heard.
void aimModulation(Patch& p) {
    const bool warp = (WarpA) (int) at(p, P::osc_a_warp_type) != WarpA::off, filter = (FilterType) (int) at(p, P::filter_type) != FilterType::off;
    const bool b = at(p, P::osc_b_level) > info(P::osc_b_level).min;
    for (auto id : {P::env2_target, P::lfo1_target, P::lfo2_target}) {
        const auto t = (ModTarget) (int) at(p, id);
        if ((t == T::oscAWarp && !warp) || (t == T::oscBPosition && !b) || (t == T::cutoff && !filter)) at(p, id) = (float) (filter ? T::cutoff : T::oscAPosition);
    }
}

// Two LFOs can swap places without a change in sound. One order keeps the labels unambiguous: a single LFO is LFO 1, and
// of two the slower one is.
void orderLfos(Patch& p) {
    const bool one = at(p, P::lfo1_amount) > 0, two = at(p, P::lfo2_amount) > 0;
    if (!two || (one && at(p, P::lfo1_rate) <= at(p, P::lfo2_rate))) return;
    const std::pair<P, P> pairs[] = {{P::lfo1_rate, P::lfo2_rate}, {P::lfo1_shape, P::lfo2_shape}, {P::lfo1_amount, P::lfo2_amount}, {P::lfo1_target, P::lfo2_target}};
    for (const auto& [a, b] : pairs) std::swap(at(p, a), at(p, b));
}

// The same goes for the oscillators, except with FM, where they have different jobs: A is the louder one.
void orderOscillators(Patch& p) {
    if ((WarpA) (int) at(p, P::osc_a_warp_type) != WarpA::fm && at(p, P::osc_b_level) > at(p, P::osc_a_level)) std::swap(at(p, P::osc_a_level), at(p, P::osc_b_level));
}

} // namespace

float Rng::next() noexcept { // SplitMix64
    std::uint64_t z = state_ += 0x9e3779b97f4a7c15u;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
    return (float) ((z ^ (z >> 31)) >> 40) / (float) (1 << 24);
}

const std::vector<Group>& groups(Character c) {
    static const std::array<std::vector<Group>, kNumCharacters> all{std::vector<Group>{{1.0f, wholeRange((P) 0, (P) (kNumPatchParams - 1))}}, makeDataGen(), makeBass(), makeLead(), makePad()};
    return all[(std::size_t) c];
}

Patch draw(Character c, Rng& rng) {
    Patch p{};
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = kParams[i].def;
    for (const auto& g : groups(c)) {
        if (rng.next() >= g.chance) continue;
        for (const auto& r : g.rules) at(p, r.id) = value(r, rng);
    }
    if (c != Character::random) aimModulation(p);
    if (c == Character::dataGen) { orderLfos(p); orderOscillators(p); }
    return p;
}

Randomiser::Randomiser() = default;
Randomiser::~Randomiser() = default;

double Randomiser::loudness(const Patch& patch, int note) {
    auto p = patch;
    at(p, P::env1_attack) = std::min(at(p, P::env1_attack), 5.0f);
    at(p, P::delay_mix) = at(p, P::reverb_mix) = 0;
    return listen(p, note, 0.6);
}

double Randomiser::listen(const Patch& p, int note, double seconds) {
    constexpr double rate = 44100;
    constexpr int block = 512;
    const int total = (int) (seconds * rate);
    if (engine_ == nullptr) {
        engine_ = std::make_unique<SynthEngine>();
        engine_->prepare(rate, block);
    }
    engine_->reset();
    for (std::size_t i = 0; i < p.size(); ++i) engine_->setParam((P) i, p[i]);
    engine_->midi(0x90, (std::uint8_t) note, 100);
    std::vector<float> left, right;
    std::array<float, block> l{}, r{};
    while ((int) left.size() < total) {
        engine_->render(l.data(), r.data(), block);
        left.insert(left.end(), l.begin(), l.end());
        right.insert(right.end(), r.begin(), r.end());
    }
    return loudest(left, right, rate);
}

std::optional<Patch> Randomiser::make(Character c, Rng& rng, double silent) {
    constexpr double wanted = -20; // the factory presets lie around -20 LUFS
    const int note = kCharacters[(int) c].note;
    Patch p{};
    bool heard = false;
    for (int tries = 0; tries < 20 && !heard; ++tries) {
        p = draw(c, rng);
        heard = loudness(p, note) > silent;
    }
    if (!heard) return std::nullopt;
    if (c == Character::random || c == Character::dataGen) return p; // their distribution must stay as it is
    constexpr double held = 3; // slow modulation and the reverb need time to show their full level
    double now = listen(p, note, held);
    for (int pass = 0; pass < 2 && std::abs(now - wanted) > 1; ++pass) { // twice, because drive answers less than fully
        for (auto id : {P::osc_a_level, P::osc_b_level, P::noise_level})
            if (at(p, id) > info(id).min) at(p, id) = std::clamp(at(p, id) + (float) (wanted - now), info(id).min + 1, info(id).max);
        if (pass == 0) now = listen(p, note, held);
    }
    return p;
}

} // namespace ssv4
