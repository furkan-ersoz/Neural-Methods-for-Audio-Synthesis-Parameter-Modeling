#include "EngineRig.h"
#include "ParamCodec.h"
#include "SynthEngine.h"
#include "TestFramework.h"
#include <cstdlib>
#include <memory>

using namespace ssv4;

TEST(Engine, allocationCounterSeesMalloc) {
    int seen = 0;
    {
        test::AllocationCounter counter;
#if defined(_WIN32) // there the counter only sees operator new and delete
        void* volatile p = ::operator new(64);
        ::operator delete(p);
#else
        void* volatile p = std::malloc(64);
        std::free(p);
#endif
        seen = counter.count();
    }
    CHECK(seen >= 2);
}

TEST(Engine, startsWithDefaults) {
    auto e = std::make_unique<SynthEngine>();
    for (const auto& p : kParams) CHECK_EQ(e->param(p.param), p.def);
}

TEST(Engine, setParamClamps) {
    auto e = std::make_unique<SynthEngine>();
    e->setParam(ParamId::filter_cutoff, 1e9f);
    CHECK_EQ(e->param(ParamId::filter_cutoff), 20000.0f);
    e->setParam(ParamId::filter_cutoff, std::nanf(""));
    CHECK_EQ(e->param(ParamId::filter_cutoff), 20000.0f);
    e->setParam(ParamId::osc_a_coarse, 3.4f);
    CHECK_EQ(e->param(ParamId::osc_a_coarse), 3.0f);
}

TEST(Engine, silentWithoutNotes) {
    for (double sr : {44100.0, 48000.0, 96000.0})
        for (int block : {1, 32, 127, 512, 4096}) {
            auto e = std::make_unique<SynthEngine>();
            e->prepare(sr, block);
            std::vector<float> l((size_t) block, 0.7f), r((size_t) block, 0.7f);
            for (int i = 0; i < 4; ++i) e->render(l.data(), r.data(), block);
            bool silent = true;
            for (int i = 0; i < block; ++i) silent = silent && l[(size_t) i] == 0.0f && r[(size_t) i] == 0.0f;
            CHECK(silent);
        }
}

TEST(Engine, worksAtEverySampleRate) {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        EngineRig rig(sr);
        rig.set(ParamId::osc_a_position, 0);
        rig.set(ParamId::env1_sustain, 100);
        const auto x = rig.play({{0.0, 0x90, 69, 127}}, 2.0).left;
        CHECK_NEAR(1200 * std::log2(analysis::peakFrequency(x, sr, 440) / 440), 0, 1);
        CHECK_NEAR(analysis::db(analysis::rms(x, x.size() / 2)), -18, 0.5); // the planned level of one full-velocity note
    }
}

TEST(Engine, randomPatchesStayFinite) {
    unsigned state = 5;
    const auto random = [&] { state = state * 1664525u + 1013904223u; return (float) (state >> 8) / 16777216.0f; };
    EngineRig rig;
    for (int patch = 0; patch < 2000; ++patch) {
        for (const auto& p : kParams) {
            const float x = random();
            rig.set(p.param, ParamCodec::toValue(p.param, x < 0.1f ? 0.0f : x > 0.9f ? 1.0f : random()));
        }
        const int note = (int) (random() * 127);
        const auto out = rig.play({{0.0, 0x90, note, 127}, {0.0, 0x90, 40, 90}, {0.04, 0x80, note, 0}}, 0.06);
        const double top = std::max(analysis::peak(out.left), analysis::peak(out.right));
        CHECK_MSG(std::isfinite(top) && top <= 1.0, std::to_string(patch) + " " + std::to_string(top));
        if (patch % 10 == 0) rig.play({{0.0, 0xB0, 120, 0}}, 0.02);
    }
}

TEST(Engine, audioThreadDoesNotAllocate) {
    auto e = std::make_unique<SynthEngine>();
    e->prepare(44100.0, 512);
    std::vector<float> l(512), r(512);
    int seen = 0;
    {
        test::AllocationCounter counter;
        for (const auto& p : kParams) e->setParam(p.param, p.max);
        e->midi(0x90, 60, 100);
        e->render(l.data(), r.data(), 512);
        e->midi(0xB0, 64, 127);
        e->midi(0xE0, 0, 96);
        e->midi(0x80, 60, 0);
        e->render(l.data(), r.data(), 0);
        e->render(l.data(), r.data(), 512);
        e->reset();
        seen = counter.count();
    }
    CHECK_EQ(seen, 0);
}

TEST(Engine, noteSeedChangesOnlyTheNoise) {
    const auto play = [](float noise, std::uint32_t seed) {
        EngineRig rig;
        rig.set(ParamId::osc_a_level, noise > -60 ? -60.0f : -6.0f);
        rig.set(ParamId::noise_level, noise);
        rig.engine->reset(seed);
        return rig.play({{0, 0x90, 60, 100}}, 0.5).left;
    };
    CHECK(play(-60, 0) == play(-60, 12345));
    CHECK(play(-6, 7) == play(-6, 7));
    const auto a = play(-6, 7), b = play(-6, 8);
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    CHECK_MSG(std::abs(ab / std::sqrt(aa * bb)) < 0.05, std::to_string(ab / std::sqrt(aa * bb)));
    CHECK_NEAR(analysis::db(std::sqrt(aa / bb)), 0, 0.5);
}

// An FM note can end while oscillator B is between two periods; B must not stay there in the next note.
static void setMovingB(EngineRig& rig, WarpA warp) {
    rig.set(ParamId::osc_a_warp_type, (float) (int) warp);
    rig.set(ParamId::osc_a_warp_amt, 80);
    rig.set(ParamId::osc_b_level, -6);
    rig.set(ParamId::lfo1_target, (float) (int) ModTarget::oscBPosition);
    rig.set(ParamId::lfo1_amount, 40); // more would hold the position at its limit for a while, where B rests
    rig.set(ParamId::lfo1_rate, 20);
    rig.set(ParamId::env1_release, 5);
}

TEST(Engine, resetLeavesNoTrace) {
    EngineRig fresh;
    setMovingB(fresh, WarpA::off);
    fresh.engine->reset();
    const auto wanted = fresh.play({{0, 0x90, 60, 100}}, 0.5);
    for (double stop = 0.1; stop < 0.106; stop += 0.0005) {
        EngineRig used;
        setMovingB(used, WarpA::fm);
        used.engine->reset();
        used.play({{0, 0x90, 48, 100}}, stop);
        setMovingB(used, WarpA::off);
        used.engine->reset();
        const auto got = used.play({{0, 0x90, 60, 100}}, 0.5);
        CHECK_MSG(got.left == wanted.left && got.right == wanted.right, std::to_string(stop));
    }
}

TEST(Engine, aFinishedNoteLeavesNoTrace) {
    EngineRig fresh;
    setMovingB(fresh, WarpA::off);
    fresh.engine->reset(1); // as if one note had been played before
    const auto wanted = fresh.play({{0, 0x90, 60, 100}}, 0.5);
    constexpr int tick = kControlTick / kOversampling;
    for (double stop = 0.1; stop < 0.106; stop += 0.0005) {
        EngineRig used;
        setMovingB(used, WarpA::fm);
        used.engine->reset();
        used.play({{0, 0x90, 48, 100}, {stop, 0x80, 48, 0}}, 0.4);
        CHECK_EQ(used.engine->soundingVoices(), 0);
        float l[tick], r[tick];
        used.engine->render(l, r, (tick - ((int) (0.4 * 44100) + used.engine->latencySamples()) % tick) % tick); // the next note starts on a tick again
        setMovingB(used, WarpA::off);
        const auto got = used.play({{0, 0x90, 60, 100}}, 0.5);
        CHECK_MSG(got.left == wanted.left && got.right == wanted.right, std::to_string(stop));
    }
}

TEST(Engine, leavingFmKeepsOscillatorBMoving) {
    int still = 0;
    for (int at = 4410; at < 4810; at += 16) {
        EngineRig rig;
        setMovingB(rig, WarpA::fm);
        rig.engine->reset();
        rig.engine->setUiEnabled(true);
        std::vector<float> l(8192), r(8192);
        const auto waveB = [&](int samples) {
            rig.engine->render(l.data(), r.data(), samples);
            rig.engine->ui().fetch();
            return rig.engine->ui().front().waveB;
        };
        rig.engine->midi(0x90, 60, 100);
        waveB(at);
        rig.set(ParamId::osc_a_warp_type, (float) (int) WarpA::off); // the key stays down
        const auto before = waveB(4096);
        still += waveB(3000) == before;
    }
    CHECK_EQ(still, 0);
}
