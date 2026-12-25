#include "Analysis.h"
#include "Envelope.h"
#include "Lfo.h"
#include "TestFramework.h"
#include "VoiceRig.h"

using namespace ssv4;
using namespace analysis;

namespace {

constexpr double kOs = 88200;

Signal envelope(const EnvelopeSettings& s, double hold, double total) {
    Envelope e;
    e.prepare(kOs);
    e.start();
    Signal x((size_t) (total * kOs));
    for (size_t i = 0; i < x.size(); i += kControlTick) {
        if ((double) i >= hold * kOs) e.release();
        e.control(s);
        e.render(&x[i], (int) std::min<size_t>(kControlTick, x.size() - i));
    }
    return x;
}

size_t firstAbove(const Signal& x, float level) {
    for (size_t i = 0; i < x.size(); ++i) if (x[i] >= level) return i;
    return x.size();
}

// Energy above about 5 kHz in a 6 ms window, relative to the signal's own peak. A click shows up here, a low sine does not.
double clickDb(const Signal& x, double sr, double at) {
    Signal hp = x;
    for (int pass = 0; pass < 4; ++pass) {
        double low = 0, a = 1 - std::exp(-2 * kPi * 5000 / sr);
        for (auto& v : hp) { low += a * (v - low); v = (float) (v - low); }
    }
    const auto from = (size_t) (std::max(0.0, at - 0.001) * sr), to = std::min(hp.size(), (size_t) ((at + 0.006) * sr));
    double top = 0;
    for (size_t i = from; i < to; ++i) top = std::max(top, (double) std::abs(hp[i]));
    return db(top / peak(x));
}

} // namespace

TEST(Envelope, timesAreReal) {
    for (float ms : {1.0f, 10.0f, 100.0f, 1000.0f}) {
        const auto x = envelope({ms, 5000, 1.0f, 100}, 5, ms / 1000.0 * 1.5 + 0.01);
        CHECK_MSG(std::abs((double) firstAbove(x, 0.98f) / kOs * 1000.0 - ms) < 0.12 * ms + 1.0, std::to_string(ms) + " " + std::to_string((double) firstAbove(x, 0.98f) / kOs * 1000.0));
    }
    // Decay and release are the time to fall by 60 dB.
    const auto d = envelope({1, 500, 0.0f, 100}, 5, 1.0);
    CHECK_NEAR(db(d[(size_t) (0.503 * kOs)]), -60, 2);
    const auto r = envelope({1, 500, 0.7f, 200}, 0.5, 1.0);
    CHECK_NEAR(db(r[(size_t) (0.7 * kOs)] / 0.7), -60, 2);
}

TEST(Envelope, reachesSustainAndSilence) {
    const auto x = envelope({2, 50, 0.4f, 100}, 0.5, 1.0);
    CHECK_NEAR(x[(size_t) (0.45 * kOs)], 0.4, 0.002);
    CHECK(x.back() == 0.0f);
    float floor = 1.0f; // the smallest value before it switches off
    for (size_t i = (size_t) (0.5 * kOs); i < x.size(); ++i) if (x[i] > 0) floor = std::min(floor, x[i]);
    CHECK_MSG(db(floor) < -80, std::to_string(db(floor)));
}

TEST(Envelope, hasNoJumps) {
    for (const auto& s : {EnvelopeSettings{1, 5, 0.5f, 5}, EnvelopeSettings{1, 5, 0.0f, 5}, EnvelopeSettings{1000, 5, 1.0f, 5}})
        for (double hold : {0.0005, 0.003, 0.05}) {
            const auto x = envelope(s, hold, 0.2);
            float jump = 0;
            for (size_t i = 1; i < x.size(); ++i) jump = std::max(jump, std::abs(x[i] - x[i - 1]));
            CHECK_MSG(jump < 0.02f, std::to_string(jump));
            CHECK(peak(x) <= 1.0001);
        }
}

TEST(Envelope, veryShortNoteStillReleases) {
    const auto x = envelope({100, 100, 1.0f, 50}, 0.004, 0.5);
    CHECK(peak(x) > 0.01 && peak(x) < 0.2);
    CHECK(x.back() == 0.0f);
}

TEST(Lfo, rateAndShapes) {
    for (auto shape : {LfoShape::sine, LfoShape::triangle, LfoShape::saw, LfoShape::square})
        for (float rate : {0.1f, 2.0f, 20.0f}) {
            Lfo lfo;
            lfo.prepare(kOs);
            lfo.start(1);
            Signal x;
            const int ticks = (int) (4.0 / rate * kOs / kControlTick);
            for (int i = 0; i < ticks; ++i) x.push_back(lfo.advance(rate, shape, kControlTick));
            int rising = 0;
            for (size_t i = 1; i < x.size(); ++i) rising += x[i - 1] < 0 && x[i] >= 0;
            CHECK_MSG(rising == 3 || rising == 4, std::string(kLfoShapeNames[(int) shape]) + " " + std::to_string(rising));
            CHECK(peak(x) <= 1.0001 && peak(x) > 0.85);
            CHECK(std::abs(mean(x)) < 0.05);
        }
}

TEST(Lfo, sampleAndHoldIsRepeatable) {
    const auto run = [](std::uint32_t seed) {
        Lfo lfo;
        lfo.prepare(kOs);
        lfo.start(seed);
        Signal x;
        for (int i = 0; i < 20000; ++i) x.push_back(lfo.advance(5.0f, LfoShape::sampleHold, kControlTick));
        return x;
    };
    const auto a = run(1);
    CHECK(a == run(1));
    CHECK(a != run(2));
    int plateaus = 0;
    for (size_t i = 60; i < a.size(); ++i) plateaus += std::abs(a[i] - a[i - 40]) < 1e-3f;
    CHECK(plateaus > 12000);
    CHECK(rms(a) > 0.3);
}

TEST(Modulation, pitchDepthIsExact) {
    VoiceRig rig;
    rig.set(ParamId::osc_a_position, 0);
    rig.set(ParamId::env1_sustain, 100);
    rig.set(ParamId::env2_sustain, 100);
    rig.set(ParamId::env2_target, (float) ModTarget::pitch);
    for (float amount : {-100.0f, -50.0f, 0.0f, 25.0f, 50.0f}) {
        rig.set(ParamId::env2_amount, amount);
        const auto x = rig.play(60, 2.0, 2.0).left;
        const double expected = noteHz(60 + 24.0 * amount / 100.0);
        CHECK_NEAR(1200 * std::log2(peakFrequency(x, 44100, expected) / expected), 0, 1.0);
    }
}

TEST(Modulation, cutoffDepthIsFiveOctaves) {
    VoiceRig rig;
    rig.set(ParamId::filter_cutoff, 500);
    rig.set(ParamId::env2_sustain, 100);
    rig.set(ParamId::env2_target, (float) ModTarget::cutoff);
    for (float amount : {-60.0f, 0.0f, 100.0f}) {
        rig.set(ParamId::env2_amount, amount);
        rig.play(60, 1.0, 1.0);
        CHECK_NEAR(std::log2(rig.voice->live().cutoff / 500.0), 5.0 * amount / 100.0, 0.02);
    }
}

TEST(Modulation, keytrackFollowsNotes) {
    VoiceRig rig;
    rig.set(ParamId::filter_cutoff, 500);
    for (float amount : {0.0f, 50.0f, 100.0f}) {
        rig.set(ParamId::filter_keytrack, amount);
        for (int note : {36, 60, 84}) {
            rig.play(note, 0.1, 0.1);
            CHECK_NEAR(std::log2(rig.voice->live().cutoff / 500.0), (note - 60) / 12.0 * amount / 100.0, 0.01);
        }
    }
}

TEST(Modulation, everySourceReachesEveryTarget) {
    struct Source { ParamId amount, target; float value; };
    const Source sources[] = {{ParamId::env2_amount, ParamId::env2_target, 60}, {ParamId::lfo1_amount, ParamId::lfo1_target, 60}, {ParamId::lfo2_amount, ParamId::lfo2_target, 60}};
    for (const auto& source : sources)
        for (int target = 1; target <= (int) ModTarget::level; ++target) {
            VoiceRig rig;
            rig.set(ParamId::osc_a_warp_type, (float) WarpA::bend);
            rig.set(ParamId::osc_a_warp_amt, 40);
            const bool targetsB = target == (int) ModTarget::oscBPosition;
            rig.set(targetsB ? ParamId::osc_b_level : ParamId::osc_a_level, -6);
            rig.set(targetsB ? ParamId::osc_a_level : ParamId::osc_b_level, -60);
            rig.set(ParamId::env2_sustain, 60);
            rig.set(ParamId::filter_cutoff, 1500);
            rig.set(source.target, (float) target);
            const auto dry = rig.play(48, 0.6, 0.6).left;
            rig.set(source.amount, source.value);
            auto wet = rig.play(48, 0.6, 0.6).left;
            for (size_t i = 0; i < wet.size(); ++i) wet[i] -= dry[i];
            CHECK_MSG(db(rms(wet) / rms(dry)) > -20, std::string(info(source.amount).id) + " -> " + kModTargetNames[target] + " " + std::to_string(db(rms(wet) / rms(dry))));

            rig.set(source.target, (float) ModTarget::off);
            CHECK(rig.play(48, 0.6, 0.6).left == dry);
        }
}

TEST(Modulation, levelOnlyAttenuates) {
    VoiceRig rig;
    rig.set(ParamId::env1_sustain, 100);
    const double plain = rms(rig.play(48, 1.0, 1.0).left, 8820);
    rig.set(ParamId::lfo1_target, (float) ModTarget::level);
    rig.set(ParamId::lfo1_rate, 5);
    rig.set(ParamId::lfo1_amount, 100);
    const auto x = rig.play(48, 1.0, 1.0).left;
    double low = 1e9, high = 0;
    for (size_t i = 8820; i + 882 < x.size(); i += 441) { const double r = rms(x, i, i + 882); low = std::min(low, r); high = std::max(high, r); }
    CHECK_MSG(db(high / plain) < 0.6 && db(high / plain) > -1.0, std::to_string(db(high / plain)));
    CHECK_MSG(db(low / plain) < -25, std::to_string(db(low / plain)));

    rig.set(ParamId::lfo1_amount, 0);
    rig.set(ParamId::env2_target, (float) ModTarget::level);
    rig.set(ParamId::env2_sustain, 100);
    rig.set(ParamId::env2_amount, 100);
    CHECK_NEAR(db(rms(rig.play(48, 1.0, 1.0).left, 8820) / plain), 0, 0.1);
    rig.set(ParamId::env2_amount, -100);
    CHECK(db(rms(rig.play(48, 1.0, 1.0).left, 8820) / plain) < -60);
}

TEST(Modulation, noiseFollowsFilterAndEnvelope) {
    VoiceRig rig;
    rig.set(ParamId::osc_a_level, -60);
    rig.set(ParamId::noise_level, -6);
    rig.set(ParamId::env1_release, 100);
    const auto x = rig.play(60, 0.5, 1.2).left;
    CHECK(rms(x, 4410, 22050) > 0.03);
    CHECK_MSG(db(rms(x, 44100, 52000)) < -120, std::to_string(db(rms(x, 44100, 52000))));
    rig.set(ParamId::filter_cutoff, 200);
    CHECK(db(rms(rig.play(60, 0.5, 0.5).left, 4410) / rms(x, 4410, 22050)) < -10);
}

TEST(Modulation, releaseDoesNotClick) {
    for (float release : {5.0f, 20.0f, 150.0f, 1000.0f})
        for (double hold : {0.002, 0.0301, 0.3003}) {
            VoiceRig rig;
            rig.set(ParamId::osc_a_position, 0);
            rig.set(ParamId::env1_attack, 20);
            rig.set(ParamId::env1_sustain, 100);
            rig.set(ParamId::env1_release, release);
            const double total = hold + release / 1000.0 * 2 + 0.05;
            const auto x = rig.play(33, hold, total).left;
            CHECK(x.back() == 0.0f);
            if (hold < 0.01) continue; // too quiet for a relative measurement
            const double tail = rig.lastSound / 44100.0;
            CHECK_MSG(clickDb(x, 44100, hold) < -60, std::to_string(release) + " ms birakma " + std::to_string(clickDb(x, 44100, hold)));
            CHECK_MSG(clickDb(x, 44100, tail) < -80, std::to_string(release) + " ms son " + std::to_string(clickDb(x, 44100, tail)));
        }
}

TEST(Modulation, defaultPatchIsBrightAndClean) {
    VoiceRig rig;
    const auto x = rig.play(60, 2.0, 2.0).left;
    const auto h = harmonics(x, 44100, noteHz(60));
    CHECK(h.inharmonicDb() < -60);
    for (size_t n : {2, 5, 20, 40}) CHECK_NEAR(h.levelDb(n), -db((double) n), 1.0);
    CHECK(peak(x) < 1.0);
}
