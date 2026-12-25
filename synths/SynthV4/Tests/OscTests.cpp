#include "OscRig.h"
#include "TestFramework.h"

using namespace ssv4;
using namespace analysis;

namespace {

constexpr size_t kFft = 1 << 16;
constexpr int kLength = (int) kFft + 4096;

std::string label(const OscRig::Settings& s, double value) {
    char text[160];
    std::snprintf(text, sizeof text, "%s pos %.2f %s %.2f %.0f Hz: %.2f", kTableNames[(int) s.table], (double) s.position,
                  kWarpANames[(int) s.warp], (double) s.warpAmount, (double) s.frequency, value);
    return text;
}

template <class F> void everyTable(std::initializer_list<float> positions, F f) {
    for (int t = 0; t < kParams[0].numChoices; ++t)
        for (float p : positions) f((Table) t, p);
}

double worstPlainAliasing(double sr, double note) {
    OscRig rig(sr);
    double worst = -200;
    std::string where;
    everyTable({0.0f, 0.25f, 0.5f, 0.75f, 1.0f}, [&](Table t, float p) {
        const auto s = OscRig::settings(t, p, noteHz(note));
        const double d = harmonics(rig.render(s, s, kLength).left, sr, s.frequency).inharmonicDb();
        if (d > worst) { worst = d; where = label(s, d); }
    });
    std::printf("     en kotu, %.0f Hz ornekleme: %s dB\n", sr, where.c_str());
    return worst;
}

double worstWarpAliasing(double sr, WarpA warp) {
    OscRig rig(sr);
    double worst = -200;
    std::string where;
    everyTable({0.0f, 0.5f, 1.0f}, [&](Table t, float p) {
        for (float amount : {0.3f, 0.7f, 1.0f}) {
            const auto s = OscRig::settings(t, p, noteHz(72), warp, amount);
            const double d = harmonics(rig.render(s, s, kLength).left, sr, s.frequency).inharmonicDb();
            if (d > worst) { worst = d; where = label(s, d); }
        }
    });
    std::printf("     en kotu, %.0f Hz ornekleme: %s dB\n", sr, where.c_str());
    return worst;
}

double worstFmAliasing(double sr) {
    OscRig rig(sr);
    double worst = -200;
    std::string where;
    everyTable({0.0f, 0.5f, 1.0f}, [&](Table t, float p) {
        for (double ratio : {0.5, 1.0, 2.0, 4.0})
            for (Table mod : {Table::basic, t}) {
                const auto a = OscRig::settings(t, p, noteHz(72), WarpA::fm, 1.0f);
                const auto b = OscRig::settings(mod, p, a.frequency * ratio);
                const double d = harmonics(rig.render(a, b, kLength).left, sr, a.frequency * std::min(1.0, ratio)).inharmonicDb();
                if (d > worst) { worst = d; where = label(a, d) + " / B " + label(b, d); }
            }
    });
    std::printf("     en kotu, %.0f Hz ornekleme: %s dB\n", sr, where.c_str());
    return worst;
}

} // namespace

// Limits come from Notlar/08: C4 -60 dB, C7 -40 dB, warp and FM at C5 -40 dB.
TEST(AliasPlain, c4At44) { CHECK(worstPlainAliasing(44100, 60) < -60); }
TEST(AliasPlain, c4At48) { CHECK(worstPlainAliasing(48000, 60) < -60); }
TEST(AliasPlain, c4At96) { CHECK(worstPlainAliasing(96000, 60) < -60); }
TEST(AliasPlain, c7At44) { CHECK(worstPlainAliasing(44100, 96) < -40); }
TEST(AliasPlain, c7At48) { CHECK(worstPlainAliasing(48000, 96) < -40); }
TEST(AliasPlain, c7At96) { CHECK(worstPlainAliasing(96000, 96) < -40); }
TEST(AliasBend, c5At44) { CHECK(worstWarpAliasing(44100, WarpA::bend) < -40); }
TEST(AliasBend, c5At96) { CHECK(worstWarpAliasing(96000, WarpA::bend) < -40); }
TEST(AliasSync, c5At44) { CHECK(worstWarpAliasing(44100, WarpA::sync) < -40); }
TEST(AliasSync, c5At96) { CHECK(worstWarpAliasing(96000, WarpA::sync) < -40); }
TEST(AliasFold, c5At44) { CHECK(worstWarpAliasing(44100, WarpA::fold) < -40); }
TEST(AliasFold, c5At96) { CHECK(worstWarpAliasing(96000, WarpA::fold) < -40); }
TEST(AliasFm, c5At44) { CHECK(worstFmAliasing(44100) < -40); }
TEST(AliasFm, c5At48) { CHECK(worstFmAliasing(48000) < -40); }
TEST(AliasFm, c5At96) { CHECK(worstFmAliasing(96000) < -40); }

TEST(Osc, basicTableIsSineSawSquare) {
    OscRig rig(44100);
    const auto h = [&](float position) {
        const auto s = OscRig::settings(Table::basic, position, noteHz(60));
        return harmonics(rig.render(s, s, kLength).left, 44100, s.frequency);
    };
    const auto sine = h(0.0f), saw = h(0.5f), square = h(1.0f);
    CHECK(sine.levelDb(2) < -70 && sine.levelDb(3) < -70);
    for (size_t n : {2, 3, 10, 30, 60, 70}) CHECK_NEAR(saw.levelDb(n), -db((double) n), 0.5);
    for (size_t n : {3, 11, 31, 61, 71}) CHECK_NEAR(square.levelDb(n), -db((double) n), 0.5);
    for (size_t n : {2, 10, 30}) CHECK(square.levelDb(n) < -60);
}

TEST(Osc, pitchIsAccurate) {
    OscRig rig(44100);
    for (int note = 24; note <= 108; note += 7) {
        const auto s = OscRig::settings(Table::basic, 0.0f, noteHz(note));
        const double f = peakFrequency(rig.render(s, s, kLength).left, 44100, s.frequency);
        CHECK_NEAR(1200.0 * std::log2(f / noteHz(note)), 0.0, 0.5);
    }
}

TEST(Osc, positionKeepsLoudness) {
    OscRig rig(44100);
    const auto ref = OscRig::settings(Table::basic, 0.5f, noteHz(48));
    const double reference = rms(rig.render(ref, ref, 16384).left, 4096);
    everyTable({0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f}, [&](Table t, float p) {
        const auto s = OscRig::settings(t, p, noteHz(48));
        const double d = db(rms(rig.render(s, s, 16384).left, 4096) / reference);
        CHECK_MSG(std::abs(d) < 1.0, label(s, d));
    });
}

TEST(Osc, tablesDiffer) {
    OscRig rig(44100);
    std::vector<std::vector<double>> spectra;
    everyTable({0.0f, 0.5f, 1.0f}, [&](Table t, float p) {
        const auto s = OscRig::settings(t, p, noteHz(48));
        auto h = harmonics(rig.render(s, s, kLength).left, 44100, s.frequency);
        for (auto& e : h.energy) e = std::sqrt(e / h.total);
        spectra.push_back(h.energy);
    });
    for (size_t i = 0; i < spectra.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
            // Start frames may coincide by design: a lone sine, or PWM's 50% pulse and Basic's square.
            if (i / 3 == j / 3 || i % 3 == 0 || j % 3 == 0) continue;
            double same = 0;
            for (size_t n = 1; n < spectra[i].size(); ++n) same += spectra[i][n] * spectra[j][n];
            CHECK_MSG(same < 0.995, std::to_string(i) + "/" + std::to_string(j) + " " + std::to_string(same));
        }
}

TEST(Warp, zeroAmountChangesNothing) {
    OscRig rig(44100);
    everyTable({0.0f, 0.37f, 1.0f}, [&](Table t, float p) {
        const auto off = OscRig::settings(t, p, noteHz(57));
        const auto dry = rig.render(off, off, 8192).left;
        for (WarpA w : {WarpA::bend, WarpA::sync, WarpA::fold, WarpA::fm}) {
            const auto s = OscRig::settings(t, p, noteHz(57), w, 0.0f);
            CHECK_MSG(rig.render(s, off, 8192).left == dry, label(s, 0));
        }
    });
}

TEST(Warp, amountIsContinuousFromZero) {
    OscRig rig(44100);
    everyTable({0.0f, 0.5f, 1.0f}, [&](Table t, float p) {
        const auto off = OscRig::settings(t, p, noteHz(57));
        const auto dry = rig.render(off, off, 8192).left;
        for (WarpA w : {WarpA::bend, WarpA::sync, WarpA::fold, WarpA::fm}) {
            const auto s = OscRig::settings(t, p, noteHz(57), w, 0.002f);
            auto wet = rig.render(s, off, 8192).left;
            for (size_t i = 0; i < wet.size(); ++i) wet[i] -= dry[i];
            const double d = db(rms(wet, 2048) / rms(dry, 2048));
            CHECK_MSG(d < -15, label(s, d));
        }
    });
}

TEST(Warp, neverSilencesAndKeepsLoudness) {
    OscRig rig(44100);
    everyTable({0.0f, 0.25f, 0.5f, 0.75f, 1.0f}, [&](Table t, float p) {
        const auto off = OscRig::settings(t, p, noteHz(48));
        const double dry = acRms(rig.render(off, off, 16384).left, 8192);
        for (WarpA w : {WarpA::bend, WarpA::sync, WarpA::fold, WarpA::fm})
            for (int i = 1; i <= 20; ++i) {
                const auto s = OscRig::settings(t, p, noteHz(48), w, (float) i / 20.0f);
                const auto out = rig.render(s, off, 16384).left;
                const double d = db(acRms(out, 8192) / dry);
                CHECK_MSG(std::abs(d) < 3.0, label(s, d));
                CHECK_MSG(std::abs(mean(out, 8192)) < 0.01, label(s, mean(out, 8192)) + " DC");
            }
    });
}

// The pitch would jump to k*f0 if (almost) all energy sat on multiples of k.
TEST(Warp, syncAndFoldKeepPitch) {
    OscRig rig(44100);
    for (float position : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
        for (WarpA w : {WarpA::sync, WarpA::fold})
            for (int i = 0; i <= 24; ++i) {
                const auto s = OscRig::settings(Table::basic, position, noteHz(48), w, (float) i / 24.0f);
                const auto h = harmonics(rig.render(s, s, 20480).left, 44100, s.frequency, 16384);
                for (size_t k = 2; k <= 8; ++k) {
                    double between = 0, all = 0;
                    for (size_t n = 1; n < h.energy.size(); ++n) { all += h.energy[n]; if (n % k) between += h.energy[n]; }
                    CHECK_MSG(between / all > 0.03, label(s, between / all) + " k=" + std::to_string(k));
                }
            }
}

TEST(Warp, amountChangesTimbre) {
    OscRig rig(44100);
    for (WarpA w : {WarpA::bend, WarpA::sync, WarpA::fold, WarpA::fm}) {
        std::vector<std::vector<double>> spectra;
        for (float amount : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
            const auto s = OscRig::settings(Table::basic, 0.0f, noteHz(48), w, amount);
            const auto b = OscRig::settings(Table::basic, 0.0f, noteHz(48));
            auto h = harmonics(rig.render(s, b, 20480).left, 44100, s.frequency, 16384);
            for (auto& e : h.energy) e = std::sqrt(e / h.total);
            spectra.push_back(h.energy);
        }
        for (size_t i = 1; i < spectra.size(); ++i) {
            double same = 0;
            for (size_t n = 1; n < spectra[i].size(); ++n) same += spectra[i][n] * spectra[i - 1][n];
            CHECK_MSG(same < 0.99, std::string(kWarpANames[(int) w]) + " " + std::to_string(i) + " " + std::to_string(same));
        }
    }
}

TEST(Warp, fmDoesNotDetune) {
    OscRig rig(44100);
    for (float position : {0.0f, 0.5f, 1.0f}) {
        const auto a = OscRig::settings(Table::basic, 0.0f, noteHz(60), WarpA::fm, 0.2f);
        const auto b = OscRig::settings(Table::basic, position, noteHz(60));
        const double f = peakFrequency(rig.render(a, b, kLength).left, 44100, a.frequency);
        CHECK_NEAR(1200.0 * std::log2(f / a.frequency), 0.0, 0.5);
    }
}

TEST(Unison, zeroIsMonoSingleVoice) {
    OscRig rig(44100);
    const auto s = OscRig::settings(Table::basic, 0.5f, noteHz(60));
    const auto out = rig.render(s, s, kLength);
    CHECK(out.left == out.right);
    CHECK(harmonics(out.left, 44100, s.frequency).inharmonicDb() < -60);
}

TEST(Unison, widensDetunesAndKeepsLoudness) {
    OscRig rig(44100);
    auto s = OscRig::settings(Table::basic, 0.5f, noteHz(60));
    const double single = rms(rig.render(s, s, 44100).left, 4096);
    double lastWidth = 0;
    for (float cents : {5.0f, 15.0f, 30.0f, 50.0f}) {
        s.unisonCents = cents;
        const auto out = rig.render(s, s, 44100 * 4);
        Signal side(out.left.size()), mid(out.left.size());
        for (size_t i = 0; i < side.size(); ++i) { side[i] = 0.5f * (out.left[i] - out.right[i]); mid[i] = 0.5f * (out.left[i] + out.right[i]); }
        const double level = db(std::hypot(rms(out.left), rms(out.right)) / std::sqrt(2.0) / single);
        const double width = rms(side) / rms(mid);
        CHECK_MSG(std::abs(level) < 1.5, std::to_string(cents) + " ct " + std::to_string(level) + " dB");
        CHECK_MSG(width > lastWidth * 1.02 || width > 0.4, std::to_string(cents) + " ct " + std::to_string(width));
        CHECK(width > 0.05);
        const double balance = db(rms(out.left) / rms(out.right));
        CHECK_MSG(std::abs(balance) < 1.0, std::to_string(balance));
        lastWidth = width;
    }
}

TEST(Osc, glideAcrossBandLimitsIsSmooth) {
    OscRig rig(44100);
    const auto s = OscRig::settings(Table::basic, 0.0f, noteHz(36));
    const auto x = rig.render(s, s, 44100, [](double t, OscRig::Settings& a, OscRig::Settings&) { a.frequency = (float) noteHz(36 + 60 * t); }).left;
    for (size_t i = 2048; i + 2 < x.size(); ++i) {
        const double w = 2 * kPi * noteHz(36 + 60 * (double) i / 44100) / 44100;
        CHECK_MSG(std::abs(x[i] - 2 * x[i - 1] + x[i - 2]) < 0.72 * w * w * 1.1 + 2e-4, std::to_string(i));
    }
}

TEST(Osc, abruptSettingsDoNotClick) {
    OscRig rig(44100);
    const auto step = [](const Signal& x, size_t from, size_t to) {
        double m = 0;
        for (size_t i = from + 1; i < to; ++i) m = std::max(m, (double) std::abs(x[i] - x[i - 1]));
        return m;
    };
    const auto run = [&](const std::function<void(OscRig::Settings&)>& change) {
        const auto s = OscRig::settings(Table::basic, 0.0f, 110.0);
        const auto x = rig.render(s, s, 16384, [&](double t, OscRig::Settings& a, OscRig::Settings&) { if (t > 0.15) change(a); }).left;
        const double steady = std::max(step(x, 2048, 6000), step(x, 12000, 16384));
        CHECK_MSG(step(x, 6000, 12000) < steady * 1.5, std::to_string(step(x, 6000, 12000) / steady));
    };
    run([](OscRig::Settings& a) { a.position = 0.05f; });
    run([](OscRig::Settings& a) { a.table = Table::harmonic; a.position = 0.05f; });
    run([](OscRig::Settings& a) { a.warp = WarpA::sync; a.warpAmount = 0.3f; });
    run([](OscRig::Settings& a) { a.warp = WarpA::fold; a.warpAmount = 0.3f; });
    run([](OscRig::Settings& a) { a.warp = WarpA::bend; a.warpAmount = 0.5f; });
    run([](OscRig::Settings& a) { a.unisonCents = 20.0f; });
}

TEST(Osc, everythingIsFinite) {
    OscRig rig(48000);
    unsigned seed = 1;
    const auto random = [&] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / (float) (1 << 24); };
    for (int i = 0; i < 300; ++i) {
        const auto make = [&] {
            auto s = OscRig::settings((Table) (int) (random() * 7.99f), random(), noteHz(-12 + 160 * random()), (WarpA) (int) (random() * 4.99f), random());
            s.unisonCents = random() * 50.0f;
            return s;
        };
        auto b = make();
        if (b.warp == WarpA::fm) b.warp = WarpA::off;
        const auto out = rig.render(make(), b, 2048);
        bool finite = true;
        for (float v : out.left) finite = finite && std::isfinite(v) && std::abs(v) < 8.0f;
        CHECK(finite);
    }
}

TEST(Osc, doesNotAllocate) {
    OscRig rig(44100);
    alignas(16) float l[kControlTick] = {}, r[kControlTick] = {}, fm[kControlTick] = {}, ol[kControlTick], orr[kControlTick];
    int seen = 0;
    {
        test::AllocationCounter counter;
        rig.a->start();
        rig.b->start();
        for (int i = 0; i < 2000; ++i) {
            auto a = OscRig::settings((Table) (i / 50 % 8), (float) (i % 100) / 100.0f, 110.0 + i, (WarpA) (i / 100 % 5), (float) (i % 37) / 37.0f);
            auto b = OscRig::settings((Table) (i / 70 % 8), (float) (i % 90) / 90.0f, 220.0 + i);
            a.unisonCents = (float) (i % 50);
            rig.b->control(b, *rig.workspace, true);
            rig.b->renderModulator(fm, kControlTick);
            rig.a->control(a, *rig.workspace, false, rig.b.get());
            rig.a->render(l, r, kControlTick, a.warp == WarpA::fm ? fm : nullptr);
            rig.b->render(l, r, kControlTick, nullptr);
            rig.decimator.process(l, r, ol, orr, kControlTick / kOversampling);
        }
        seen = counter.count();
    }
    CHECK_EQ(seen, 0);
}

TEST(Decimator, flatPassbandDeepStopband) {
    const auto gain = [](double cyclesPerOutputSample) {
        Decimator d;
        d.prepare();
        const int n = 4096;
        std::vector<float> in((size_t) n * 2), l((size_t) n), r((size_t) n);
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) std::sin(kPi * cyclesPerOutputSample * (double) i);
        d.process(in.data(), in.data(), l.data(), r.data(), n);
        CHECK(l == r);
        return db(rms(l, 512) * std::sqrt(2.0));
    };
    for (double f : {0.01, 0.1, 0.2, 0.3, 0.4, 0.44}) CHECK_NEAR(gain(f), 0.0, 0.05);
    for (double f : {0.51, 0.55, 0.6, 0.7, 0.83, 0.97}) CHECK_MSG(gain(f) < -75, std::to_string(f) + " " + std::to_string(gain(f)));
}

TEST(Decimator, reportsLatency) {
    Decimator d;
    d.prepare();
    std::vector<float> in(1024), l(512), r(512);
    in[0] = 1.0f;
    d.process(in.data(), in.data(), l.data(), r.data(), 512);
    size_t best = 0;
    for (size_t i = 0; i < l.size(); ++i) if (std::abs(l[i]) > std::abs(l[best])) best = i;
    CHECK_EQ((int) best, Decimator::kLatency);
}
