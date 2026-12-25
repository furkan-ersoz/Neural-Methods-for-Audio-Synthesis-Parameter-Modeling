#include "ParamCodec.h"
#include "TestFramework.h"
#include <cstring>
#include <map>
#include <set>

using namespace ssv4;

namespace {

struct Expected { const char* id; Curve curve; float min, max, def; };

// Written by hand from the approved table, so a schema edit cannot silently change the instrument.
const Expected kApproved[] = {
    {"osc_a_table", Curve::choice, 0, 7, 0},
    {"osc_a_position", Curve::linear, 0, 100, 50},
    {"osc_a_warp_type", Curve::choice, 0, 4, 0},
    {"osc_a_warp_amt", Curve::linear, 0, 100, 0},
    {"osc_a_coarse", Curve::integer, -24, 24, 0},
    {"osc_a_fine", Curve::linear, -50, 50, 0},
    {"osc_a_unison", Curve::square, 0, 50, 0},
    {"osc_a_level", Curve::linear, -60, 0, -6},
    {"osc_b_table", Curve::choice, 0, 7, 0},
    {"osc_b_position", Curve::linear, 0, 100, 50},
    {"osc_b_warp_type", Curve::choice, 0, 3, 0},
    {"osc_b_warp_amt", Curve::linear, 0, 100, 0},
    {"osc_b_coarse", Curve::integer, -24, 24, 0},
    {"osc_b_fine", Curve::linear, -50, 50, 0},
    {"osc_b_unison", Curve::square, 0, 50, 0},
    {"osc_b_level", Curve::linear, -60, 0, -60},
    {"noise_color", Curve::linear, 0, 100, 50},
    {"noise_level", Curve::linear, -60, 0, -60},
    {"filter_type", Curve::choice, 0, 5, 2},
    {"filter_cutoff", Curve::log, 20, 20000, 20000},
    {"filter_resonance", Curve::linear, 0, 100, 0},
    {"filter_drive", Curve::linear, 0, 24, 0},
    {"filter_keytrack", Curve::linear, 0, 100, 0},
    {"env1_attack", Curve::log, 1, 10000, 2},
    {"env1_decay", Curve::log, 5, 10000, 300},
    {"env1_sustain", Curve::linear, 0, 100, 70},
    {"env1_release", Curve::log, 5, 10000, 150},
    {"env2_attack", Curve::log, 1, 10000, 1},
    {"env2_decay", Curve::log, 5, 10000, 300},
    {"env2_sustain", Curve::linear, 0, 100, 0},
    {"env2_release", Curve::log, 5, 10000, 300},
    {"env2_target", Curve::choice, 0, 6, 5},
    {"env2_amount", Curve::signedSquare, -100, 100, 0},
    {"lfo1_rate", Curve::log, 0.1f, 20, 2},
    {"lfo1_shape", Curve::choice, 0, 4, 0},
    {"lfo1_amount", Curve::square, 0, 100, 0},
    {"lfo1_target", Curve::choice, 0, 6, 1},
    {"lfo2_rate", Curve::log, 0.1f, 20, 2},
    {"lfo2_shape", Curve::choice, 0, 4, 0},
    {"lfo2_amount", Curve::square, 0, 100, 0},
    {"lfo2_target", Curve::choice, 0, 6, 5},
    {"delay_time", Curve::log, 20, 2000, 375},
    {"delay_feedback", Curve::linear, 0, 90, 35},
    {"delay_mix", Curve::linear, 0, 100, 0},
    {"reverb_decay", Curve::log, 0.2f, 10, 2},
    {"reverb_tone", Curve::log, 1000, 16000, 6000},
    {"reverb_mix", Curve::linear, 0, 100, 0},
    {"master_volume", Curve::linear, -60, 6, 0},
    {"master_tune", Curve::linear, -100, 100, 0},
    {"bend_range", Curve::integer, 1, 24, 2},
    {"velocity_amount", Curve::linear, 0, 100, 50},
};

ParamId id(const char* name) {
    for (const auto& p : kParams) if (!std::strcmp(p.id, name)) return p.param;
    CHECK_MSG(false, name);
    return ParamId{};
}

std::string text(const char* name, float value) {
    char buffer[32];
    ParamCodec::toText(id(name), value, buffer, sizeof buffer);
    return buffer;
}

} // namespace

TEST(Params, matchApprovedTable) {
    CHECK_EQ(kNumPatchParams, 47);
    CHECK_EQ(kNumParams, 51);
    CHECK_EQ((int) std::size(kApproved), kNumParams);
    for (int i = 0; i < kNumParams; ++i) {
        const auto& p = kParams[i];
        const auto& e = kApproved[i];
        CHECK_EQ(std::string(p.id), std::string(e.id));
        CHECK_EQ((int) p.param, i);
        CHECK_MSG(p.curve == e.curve, e.id);
        CHECK_MSG(p.min == e.min && p.max == e.max && p.def == e.def, e.id);
    }
}

TEST(Params, moduleCounts) {
    std::map<std::string, int> n;
    for (const auto& p : kParams) ++n[p.module];
    const std::map<std::string, int> expected{{"osc_a", 8}, {"osc_b", 8}, {"noise", 2}, {"filter", 5}, {"env1", 4},
        {"env2", 6}, {"lfo1", 4}, {"lfo2", 4}, {"delay", 3}, {"reverb", 3}, {"play", 4}};
    CHECK(n == expected);
}

TEST(Params, choices) {
    const std::vector<std::string> tables{"Basic", "PWM", "Harmonic", "Formant", "Organ", "Digital", "Vocal", "Metallic"};
    const std::vector<std::string> warps{"Off", "Bend", "Sync", "Fold", "FM"};
    const std::vector<std::string> targets{"Off", "Pitch", "Osc A Position", "Osc A Warp", "Osc B Position", "Cutoff", "Level"};
    const auto check = [](const char* name, std::vector<std::string> expected) {
        const auto& p = info(id(name));
        CHECK_EQ(p.numChoices, (int) expected.size());
        for (int i = 0; i < p.numChoices && i < (int) expected.size(); ++i) CHECK_EQ(std::string(p.choices[i]), expected[(size_t) i]);
    };
    check("osc_a_table", tables);
    check("osc_b_table", tables);
    check("osc_a_warp_type", warps);
    check("osc_b_warp_type", {"Off", "Bend", "Sync", "Fold"});
    check("filter_type", {"Off", "LP12", "LP24", "HP12", "BP12", "Notch"});
    for (const char* t : {"env2_target", "lfo1_target", "lfo2_target"}) check(t, targets);
    for (const char* s : {"lfo1_shape", "lfo2_shape"}) check(s, {"Sine", "Triangle", "Saw", "Square", "S&H"});
}

TEST(Params, normRoundTripAndMonotonic) {
    for (const auto& p : kParams) {
        CHECK_NEAR(ParamCodec::toValue(p.param, 0.0f), p.min, 1e-6 * std::abs(p.max));
        CHECK_NEAR(ParamCodec::toValue(p.param, 1.0f), p.max, 1e-6 * std::abs(p.max));
        CHECK_MSG(std::abs(ParamCodec::toValue(p.param, ParamCodec::toNorm(p.param, p.def)) - p.def) <= 1e-4f * (std::abs(p.def) + 1.0f), p.id);
        float last = p.min;
        for (int i = 0; i <= 1000; ++i) {
            const float norm = (float) i / 1000.0f;
            const float v = ParamCodec::toValue(p.param, norm);
            CHECK_MSG(v >= last && v <= p.max, p.id);
            last = v;
            const bool stepped = p.curve == Curve::integer || p.curve == Curve::choice;
            const float back = ParamCodec::toNorm(p.param, v);
            if (stepped) CHECK_MSG(ParamCodec::toValue(p.param, back) == v, p.id);
            else CHECK_MSG(std::abs(back - norm) < 1e-3f, p.id);
        }
    }
}

TEST(Params, outOfRangeAndNanAreSafe) {
    for (const auto& p : kParams) {
        CHECK_EQ(ParamCodec::clamp(p.param, -1e9f), p.min);
        CHECK_EQ(ParamCodec::clamp(p.param, 1e9f), p.max);
        CHECK_EQ(ParamCodec::clamp(p.param, std::nanf("")), p.def);
        CHECK(ParamCodec::toValue(p.param, -1.0f) >= p.min);
        CHECK(ParamCodec::toValue(p.param, 2.0f) <= p.max);
    }
}

TEST(Params, steppedTiesRoundToEven) {
    CHECK_EQ(ParamCodec::toValue(id("filter_type"), 0.5f), 2.0f);
    CHECK_EQ(ParamCodec::toValue(id("bend_range"), 0.5f), 12.0f);
}

TEST(Params, levelsReachSilence) {
    for (const char* name : {"osc_a_level", "osc_b_level", "noise_level", "master_volume"}) {
        CHECK(info(id(name)).offAtMin);
        CHECK_EQ(ParamCodec::toGain(id(name), -60.0f), 0.0f);
        CHECK_NEAR(ParamCodec::toGain(id(name), -6.0f), 0.501187, 1e-5);
        CHECK_NEAR(ParamCodec::toGain(id(name), 0.0f), 1.0, 1e-6);
    }
}

TEST(Params, textUsesRealUnits) {
    CHECK_EQ(text("filter_cutoff", 440.0f), std::string("440 Hz"));
    CHECK_EQ(text("filter_cutoff", 20000.0f), std::string("20.0 kHz"));
    CHECK_EQ(text("lfo1_rate", 0.1f), std::string("0.10 Hz"));
    CHECK_EQ(text("env1_attack", 2.0f), std::string("2.00 ms"));
    CHECK_EQ(text("env1_attack", 1500.0f), std::string("1.50 s"));
    CHECK_EQ(text("reverb_decay", 2.0f), std::string("2.00 s"));
    CHECK_EQ(text("osc_a_level", -6.0f), std::string("-6.0 dB"));
    CHECK_EQ(text("osc_b_level", -60.0f), std::string("Off"));
    CHECK_EQ(text("osc_a_coarse", 7.0f), std::string("+7 st"));
    CHECK_EQ(text("osc_a_fine", -12.5f), std::string("-12.5 ct"));
    CHECK_EQ(text("env2_amount", 25.0f), std::string("+25.0 %"));
    CHECK_EQ(text("osc_a_warp_type", 4.0f), std::string("FM"));
}

TEST(Params, textRoundTrip) {
    for (const auto& p : kParams)
        for (int i = 0; i <= 50; ++i) {
            const float v = ParamCodec::toValue(p.param, (float) i / 50.0f);
            char buffer[32];
            ParamCodec::toText(p.param, v, buffer, sizeof buffer);
            const float back = ParamCodec::fromText(p.param, buffer);
            CHECK_MSG(std::abs(back - v) <= 0.006f * std::abs(v) + 0.051f, std::string(p.id) + " " + buffer);
        }
    CHECK_NEAR(ParamCodec::fromText(id("filter_cutoff"), "1.5k"), 1500, 0.01);
    CHECK_NEAR(ParamCodec::fromText(id("filter_cutoff"), "1,5 kHz"), 1500, 0.01);
    CHECK_NEAR(ParamCodec::fromText(id("env1_decay"), "2 s"), 2000, 0.01);
    CHECK_EQ(ParamCodec::fromText(id("filter_cutoff"), "abc"), 20000.0f);
}
