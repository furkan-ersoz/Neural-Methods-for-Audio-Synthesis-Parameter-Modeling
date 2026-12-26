#include "Characters.h"
#include "EngineRig.h"
#include "Perception.h"
#include "TestFramework.h"
#include <chrono>
#include <cstdlib>

using namespace ssv4;
using namespace analysis;

namespace {

float at(const Patch& p, ParamId id) { return p[(size_t) id]; }

EngineRig::Output play(const Patch& p, std::vector<int> notes, double hold, double total) {
    EngineRig rig;
    for (size_t i = 0; i < p.size(); ++i) rig.set((ParamId) i, p[i]);
    std::vector<MidiEvent> e;
    for (int n : notes) e.push_back({0, 0x90, n, 100});
    for (int n : notes) e.push_back({hold, 0x80, n, 0});
    return rig.play(e, total);
}

// Share of the sound's energy below a frequency.
double shareBelow(const Signal& x, double hz) {
    constexpr size_t n = 65536;
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < std::min(n, x.size()); ++i) a[i] = x[i];
    fft(a);
    double low = 0, all = 0;
    for (size_t k = 1; k < n / 2; ++k) { const double e = std::norm(a[k]); all += e; if ((double) k * 44100 / n < hz) low += e; }
    return low / all;
}

double median(std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }

} // namespace

TEST(Random, valuesStayInTheirRanges) {
    for (int c = 0; c < kNumCharacters; ++c) {
        Rng rng(1);
        for (int i = 0; i < 5000; ++i) {
            const auto p = draw((Character) c, rng);
            for (const auto& info : kParams) {
                if ((int) info.param >= kNumPatchParams) continue;
                const float v = at(p, info.param);
                CHECK_MSG(v >= info.min && v <= info.max, info.id);
                if (info.curve == Curve::choice || info.curve == Curve::integer) CHECK_MSG(v == std::round(v), info.id);
            }
        }
    }
}

TEST(Random, sameSeedSamePatch) {
    for (int c = 0; c < kNumCharacters; ++c) {
        Rng a(42), b(42), other(43);
        Randomiser one, two;
        two.make(Character::pad, other); // what came before must not matter
        const auto x = one.make((Character) c, a), y = two.make((Character) c, b);
        CHECK(x.has_value() && x == y);
        CHECK(one.make((Character) c, a) != x);
    }
}

TEST(Random, randomIsEvenOverEveryKnob) {
    constexpr int draws = 20000;
    std::array<std::array<int, 10>, kNumPatchParams> tenth{};
    std::array<std::array<int, 64>, kNumPatchParams> step{};
    Rng rng(5);
    for (int i = 0; i < draws; ++i) {
        const auto p = draw(Character::random, rng);
        for (size_t k = 0; k < p.size(); ++k) {
            const auto& info = kParams[k];
            if (info.curve == Curve::choice || info.curve == Curve::integer) ++step[k][(size_t) (p[k] - info.min)];
            else ++tenth[k][(size_t) std::min(9.0f, 10 * ParamCodec::toNorm(info.param, p[k]))];
        }
    }
    for (size_t k = 0; k < tenth.size(); ++k) {
        const auto& info = kParams[k];
        const bool steps = info.curve == Curve::choice || info.curve == Curve::integer;
        const int n = steps ? (int) (info.max - info.min) + 1 : 10;
        for (int i = 0; i < n; ++i) {
            const double expected = (double) draws / n, seen = steps ? step[k][(size_t) i] : tenth[k][(size_t) i];
            CHECK_MSG(std::abs(seen - expected) < 5 * std::sqrt(expected), std::string(info.id) + " " + std::to_string(i) + ": " + std::to_string(seen));
        }
    }
}

TEST(Random, spreadsHaveTheirShape) {
    // Bass: cutoff even over octaves, position even over percent, resonance mostly in the middle.
    Rng rng(9);
    int cutoffLow = 0, positionLow = 0, resonanceMiddle = 0;
    constexpr int draws = 10000;
    for (int i = 0; i < draws; ++i) {
        const auto p = draw(Character::bass, rng);
        cutoffLow += at(p, ParamId::filter_cutoff) < std::sqrt(180.0f * 2500.0f);
        positionLow += at(p, ParamId::osc_a_position) < 30;
        resonanceMiddle += std::abs(at(p, ParamId::filter_resonance) - 27.5f) < 27.5f / 3;
    }
    CHECK_NEAR(cutoffLow / (double) draws, 0.5, 0.02);
    CHECK_NEAR(positionLow / (double) draws, 0.5, 0.02);
    CHECK_NEAR(resonanceMiddle / (double) draws, 0.68, 0.05); // an even spread would give 0.33
}

TEST(Random, dataGenLabelsAreUnambiguous) {
    Rng rng(3);
    std::array<int, 3> lfos{};
    int b = 0;
    for (int i = 0; i < 10000; ++i) {
        const auto p = draw(Character::dataGen, rng);
        const bool one = at(p, ParamId::lfo1_amount) > 0, two = at(p, ParamId::lfo2_amount) > 0;
        ++lfos[(size_t) (one + two)];
        CHECK(one || !two);
        if (two) CHECK(at(p, ParamId::lfo1_rate) <= at(p, ParamId::lfo2_rate));
        if (one) CHECK(at(p, ParamId::lfo1_rate) >= 0.2499f);
        CHECK(at(p, ParamId::osc_a_level) >= -24);
        CHECK((WarpA) (int) at(p, ParamId::osc_a_warp_type) == WarpA::fm || at(p, ParamId::osc_a_level) >= at(p, ParamId::osc_b_level));
        b += at(p, ParamId::osc_b_level) > -60;
        for (auto id : {ParamId::env2_target, ParamId::lfo1_target, ParamId::lfo2_target}) {
            const auto t = (ModTarget) (int) at(p, id);
            CHECK(t != ModTarget::oscAWarp || at(p, ParamId::osc_a_warp_type) > 0);
            CHECK(t != ModTarget::cutoff || at(p, ParamId::filter_type) > 0);
            CHECK(t != ModTarget::oscBPosition || at(p, ParamId::osc_b_level) > -60);
        }
    }
    CHECK_NEAR(b / 10000.0, 0.5, 0.03);
    CHECK_NEAR(lfos[1] / 10000.0, 0.5, 0.03);
}

TEST(Random, dataGenAttackIsEvenUpToThreeSeconds) {
    constexpr int draws = 20000;
    std::array<int, 10> tenth{};
    const float end = ParamCodec::toNorm(ParamId::env1_attack, 3000);
    float longest = 0;
    Rng rng(6);
    for (int i = 0; i < draws; ++i) {
        const float v = at(draw(Character::dataGen, rng), ParamId::env1_attack);
        longest = std::max(longest, v);
        ++tenth[(size_t) std::min(9.0f, 10 * ParamCodec::toNorm(ParamId::env1_attack, v) / end)];
    }
    CHECK(longest <= 3000 && longest > 2900);
    for (int n : tenth) CHECK_MSG(std::abs(n - draws / 10.0) < 5 * std::sqrt(draws / 10.0), std::to_string(n));
}

TEST(Random, aRejectedPatchIsNeverReturned) {
    Randomiser randomiser;
    for (int c = 0; c < kNumCharacters; ++c) {
        Rng rng(1);
        CHECK(!randomiser.make((Character) c, rng, 100).has_value()); // nothing is that loud
    }
}

TEST(Random, everyPatchIsHeardAndCharactersAreEquallyLoud) {
    Randomiser randomiser;
    for (int c = 0; c < kNumCharacters; ++c) {
        Rng rng(11);
        const int note = kCharacters[c].note;
        std::vector<double> loud;
        double slowest = 0, total = 0, highest = 0;
        for (int i = 0; i < 40; ++i) {
            const auto start = std::chrono::steady_clock::now();
            const auto p = randomiser.make((Character) c, rng).value();
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            total += ms;
            slowest = std::max(slowest, ms);
            CHECK(randomiser.loudness(p, note) > -45);
            if (c < (int) Character::bass) continue;
            const auto x = play(p, {note}, 3.0, 3.5);
            loud.push_back(loudest(x.left, x.right, 44100));
            const auto chord = play(p, c == (int) Character::bass ? std::vector<int>{note} : std::vector<int>{note, note + 4, note + 7, note + 12}, 1.0, 1.5);
            highest = std::max(highest, (double) std::max(peak(chord.left), peak(chord.right)));
            CHECK_MSG(loud.back() > -26 && loud.back() < -14, std::string(kCharacters[c].id) + " " + std::to_string(i) + ": " + std::to_string(loud.back()));
        }
        if (std::getenv("SSV4_PRINT")) {
            std::printf("  %-8s ortalama %.0f ms, en yavas %.0f ms", kCharacters[c].id, total / 40, slowest);
            if (!loud.empty()) std::printf(", %.1f .. %.1f (orta %.1f) LUFS, akor tepe %.2f", *std::min_element(loud.begin(), loud.end()), *std::max_element(loud.begin(), loud.end()), median(loud), highest);
            std::printf("\n");
        }
    }
}

TEST(Random, charactersSoundLikeTheirNames) {
    Randomiser randomiser;
    std::array<double, kNumCharacters> low{}, start{}, end{};
    for (auto c : {Character::random, Character::bass, Character::lead, Character::pad}) {
        Rng rng(21);
        std::vector<double> lows, starts, ends;
        for (int i = 0; i < 40; ++i) {
            const auto x = play(randomiser.make(c, rng).value(), {kCharacters[(int) c].note}, 2.0, 4.0).left;
            const auto rms = [&](double from, double to) { double e = 0; for (auto k = (size_t) (from * 44100); k < (size_t) (to * 44100); ++k) e += x[k] * x[k]; return std::sqrt(e / ((to - from) * 44100)); };
            double top = 0;
            for (double t = 0; t < 1.9; t += 0.1) top = std::max(top, rms(t, t + 0.1));
            lows.push_back(shareBelow(x, 250));
            starts.push_back(20 * std::log10(rms(0, 0.1) / top + 1e-6)); // near 0 dB: speaks at once
            ends.push_back(20 * std::log10(rms(2.5, 2.6) / top + 1e-6)); // half a second after the key is released
        }
        low[(size_t) c] = median(lows);
        start[(size_t) c] = median(starts);
        end[(size_t) c] = median(ends);
        if (std::getenv("SSV4_PRINT")) std::printf("  %-8s 250 Hz alti %.0f%%, ilk 0,1 sn %.0f dB, birakinca 0,5 sn sonra %.0f dB\n", kCharacters[(int) c].id, 100 * median(lows), median(starts), median(ends));
    }
    CHECK(low[(size_t) Character::bass] > 0.7);
    CHECK(low[(size_t) Character::lead] < 0.3);
    CHECK(start[(size_t) Character::bass] > -6 && start[(size_t) Character::lead] > -6);
    CHECK(start[(size_t) Character::pad] < -10);
    CHECK(end[(size_t) Character::bass] < -50);
    CHECK(end[(size_t) Character::pad] > -25);
}
