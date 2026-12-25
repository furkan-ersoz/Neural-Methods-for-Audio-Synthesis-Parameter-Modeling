#include "SynthEngine.h"
#include "TestFramework.h"
#include <cstdlib>
#include <memory>

using namespace ssv4;

TEST(Engine, allocationCounterSeesMalloc) {
    int seen = 0;
    {
        test::AllocationCounter counter;
        void* volatile p = std::malloc(64);
        std::free(p);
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
