#include "EngineRig.h"
#include "TestFramework.h"

using namespace ssv4;
using namespace analysis;

namespace {

using Events = std::vector<MidiEvent>;

void sines(EngineRig& rig, float releaseMs) {
    rig.set(ParamId::osc_a_position, 0);
    rig.set(ParamId::env1_sustain, 100);
    rig.set(ParamId::env1_release, releaseMs);
}

void on(Events& e, double at, std::initializer_list<int> notes, int velocity = 100) { for (int n : notes) e.push_back({at, 0x90, n, velocity}); }
void off(Events& e, double at, std::initializer_list<int> notes) { for (int n : notes) e.push_back({at, 0x80, n, 0}); }

// Level of one note's sine within [from, from + 0.25 s), found by correlating with its exact frequency.
double noteDb(const Signal& x, double sr, int note, double from) {
    const auto start = (size_t) (from * sr), n = (size_t) (0.25 * sr);
    double re = 0, im = 0, w = 0;
    for (size_t i = 0; i < n && start + i < x.size(); ++i) {
        const double h = 0.5 - 0.5 * std::cos(2 * kPi * (double) i / (double) n), p = 2 * kPi * noteHz(note) * (double) i / sr;
        re += h * x[start + i] * std::cos(p);
        im += h * x[start + i] * std::sin(p);
        w += h;
    }
    return db(2 * std::hypot(re, im) / w);
}

double clickDb(const Signal& x, double sr, double from, double to) {
    Signal hp = x;
    for (int pass = 0; pass < 4; ++pass) {
        double low = 0, a = 1 - std::exp(-2 * kPi * 5000 / sr);
        for (auto& v : hp) { low += a * (v - low); v = (float) (v - low); }
    }
    double top = 0;
    for (auto i = (size_t) (from * sr); i < std::min(hp.size(), (size_t) (to * sr)); ++i) top = std::max(top, (double) std::abs(hp[i]));
    return db(top / peak(x));
}

} // namespace

TEST(Midi, everyChordNoteSounds) {
    for (int block : {64, 512}) {
        EngineRig rig;
        sines(rig, 800 * 6.9f); // the V3 measurement used a time constant of 0.8 s
        Events e;
        on(e, 0.0, {60, 64, 67, 71}); off(e, 0.4, {60, 64, 67, 71});
        on(e, 0.5, {57, 60, 64, 69}); off(e, 0.9, {57, 60, 64, 69});
        on(e, 1.0, {53, 57, 60, 65});
        const auto x = rig.play(e, 1.6, block).left;
        for (int n : {53, 57, 60, 65}) CHECK_MSG(noteDb(x, 44100, n, 1.1) > -30, std::to_string(n) + " " + std::to_string(noteDb(x, 44100, n, 1.1)));
        CHECK(noteDb(x, 44100, 50, 1.1) < -45);
    }
}

TEST(Midi, chordOnTopOfSixteenVoicesIsComplete) {
    EngineRig rig;
    sines(rig, 100);
    Events e;
    for (int i = 0; i < 16; ++i) on(e, 0.01 * i, {30 + 2 * i});
    on(e, 0.5, {73, 77, 80, 84});
    const auto x = rig.play(e, 1.0).left;
    for (int n : {73, 77, 80, 84}) CHECK_MSG(noteDb(x, 44100, n, 0.6) > -30, std::to_string(n));
    for (int n : {30, 32, 34, 36}) CHECK(!rig.engine->isSounding(n));
    for (int n = 38; n <= 60; n += 2) CHECK(rig.engine->isSounding(n));
    CHECK_EQ(rig.engine->soundingVoices(), 16);
}

TEST(Midi, stealingPrefersReleasedNotes) {
    EngineRig rig;
    sines(rig, 5000);
    Events e;
    for (int i = 0; i < 16; ++i) on(e, 0.01 * i, {40 + i});
    off(e, 0.3, {50, 51});
    on(e, 0.4, {90, 91});
    rig.play(e, 0.6);
    for (int n = 40; n < 56; ++n) CHECK_EQ((int) rig.engine->isSounding(n), (int) (n != 50 && n != 51));
    CHECK(rig.engine->isSounding(90) && rig.engine->isSounding(91));
}

TEST(Midi, newNoteStartsAtOnceWhenFull) {
    const auto onset = [](bool full) {
        EngineRig rig;
        sines(rig, 100);
        rig.set(ParamId::env1_attack, 1);
        Events e;
        if (full) for (int i = 0; i < 16; ++i) on(e, 0, {24 + i}, 1);
        e.push_back({0.5, 0x90, 96, 127});
        const auto x = rig.play(e, 0.6).left;
        Signal hp = x;
        for (int pass = 0; pass < 3; ++pass) { double low = 0; for (auto& v : hp) { low += 0.2 * (v - low); v = (float) (v - low); } }
        for (size_t i = (size_t) (0.45 * 44100); i < hp.size(); ++i) if (std::abs(hp[i]) > 0.01f) return (double) i / 44100;
        return 0.0;
    };
    CHECK_NEAR(onset(true), onset(false), 0.0005);
    CHECK_NEAR(onset(false), 0.5, 0.0015);
}

TEST(Midi, noStuckNotes) {
    EngineRig rig;
    sines(rig, 50);
    Events e;
    for (int i = 0; i < 16; ++i) on(e, 0, {48 + i});
    on(e, 0.5, {72}); off(e, 0.504, {72});
    for (int i = 0; i < 16; ++i) off(e, 1.0, {48 + i});
    const auto x = rig.play(e, 2.0).left;
    CHECK_EQ(rig.engine->soundingVoices(), 0);
    CHECK_MSG(db(rms(x, 66150)) < -120, std::to_string(db(rms(x, 66150))));
}

TEST(Midi, onAndOffInTheSameInstant) {
    EngineRig rig;
    sines(rig, 20);
    Events e;
    on(e, 0.1, {60}); off(e, 0.1, {60});
    on(e, 0.2, {64}); e.push_back({0.2002, 0x90, 64, 0}); // velocity 0 is a note-off
    rig.play(e, 1.0);
    CHECK_EQ(rig.engine->soundingVoices(), 0);
}

TEST(Midi, velocity) {
    const auto level = [](float amount, int velocity) {
        EngineRig rig;
        sines(rig, 100);
        rig.set(ParamId::velocity_amount, amount);
        return db(rms(rig.play({{0, 0x90, 60, velocity}}, 0.5).left, 8820));
    };
    const double v = 20 * std::log10(127.0 / 32.0);
    CHECK_NEAR(level(0, 127) - level(0, 32), 0, 0.1);
    CHECK_NEAR(level(50, 127) - level(50, 32), v, 0.1);
    CHECK_NEAR(level(100, 127) - level(100, 32), 2 * v, 0.1);
}

TEST(Midi, sustainPedal) {
    EngineRig rig;
    sines(rig, 50);
    Events e{{0, 0xB0, 64, 127}, {0.1, 0x90, 60, 100}, {0.3, 0x80, 60, 0}, {0.3, 0x90, 67, 100}, {1.0, 0xB0, 64, 0}};
    const auto x = rig.play(e, 1.6).left;
    CHECK(noteDb(x, 44100, 60, 0.7) > -30);
    CHECK_MSG(noteDb(x, 44100, 60, 1.3) < -80, std::to_string(noteDb(x, 44100, 60, 1.3))); // released with the pedal
    CHECK(noteDb(x, 44100, 67, 1.3) > -30);  // its key is still down
    CHECK_EQ(rig.engine->soundingVoices(), 1);
}

TEST(Midi, repeatedNotesUnderPedalDoNotPileUp) {
    EngineRig rig;
    sines(rig, 50);
    Events e{{0, 0xB0, 64, 127}};
    for (int i = 0; i < 40; ++i) { on(e, 0.1 + 0.1 * i, {60}); off(e, 0.15 + 0.1 * i, {60}); }
    rig.play(e, 4.5);
    CHECK_EQ(rig.engine->soundingVoices(), 1);
}

TEST(Midi, pitchBend) {
    for (float range : {2.0f, 12.0f})
        for (int value : {0, 8192, 16383}) {
            EngineRig rig;
            sines(rig, 50);
            rig.set(ParamId::bend_range, range);
            const auto x = rig.play({{0, 0x90, 60, 100}, {0.05, 0xE0, value & 127, value >> 7}}, 2.0).left;
            const double expected = noteHz(60 + range * (value == 0 ? -1.0 : value == 8192 ? 0.0 : 1.0));
            CHECK_NEAR(1200 * std::log2(peakFrequency(x, 44100, expected) / expected), 0, 1.5);
        }
}

TEST(Midi, modWheelIsVibrato) {
    EngineRig rig;
    sines(rig, 50);
    const auto swing = [&](int wheel) {
        const auto x = rig.play({{0, 0xB0, 1, wheel}, {0, 0x90, 69, 100}, {1.99, 0x80, 69, 0}}, 2.0).left;
        double low = 1e9, high = 0, last = 0;
        for (size_t i = 22050; i + 1 < 84000; ++i)
            if (x[i] < 0 && x[i + 1] >= 0) {
                const double t = (double) i + x[i] / (double) (x[i] - x[i + 1]);
                if (last > 0) { low = std::min(low, 44100 / (t - last)); high = std::max(high, 44100 / (t - last)); }
                last = t;
            }
        return std::pair{1200 * std::log2(low / 440), 1200 * std::log2(high / 440)};
    };
    const auto still = swing(0), full = swing(127);
    CHECK(std::abs(still.first) < 1 && std::abs(still.second) < 1);
    CHECK_NEAR(full.first, -50, 3);
    CHECK_NEAR(full.second, 50, 3);
}

TEST(Midi, allNotesOffAndAllSoundOff) {
    for (int cc : {120, 123}) {
        EngineRig rig;
        sines(rig, 200);
        Events e{{0, 0xB0, 64, 127}};
        on(e, 0.1, {60, 64, 67});
        off(e, 0.2, {64});
        e.push_back({0.5, 0xB0, cc, 0});
        const auto x = rig.play(e, 1.5).left;
        CHECK_EQ(rig.engine->soundingVoices(), 0);
        CHECK(db(rms(x, 22050 + 22050)) < -120);
        const double soon = db(rms(x, 22050 + 441, 22050 + 882));
        CHECK_MSG(cc == 120 ? soon < -100 : soon > -40, std::to_string(soon));
        CHECK_MSG(clickDb(x, 44100, 0.49, 0.52) < -50, std::to_string(clickDb(x, 44100, 0.49, 0.52)));
    }
}

TEST(Midi, resetControllers) {
    EngineRig rig;
    sines(rig, 50);
    rig.play({{0, 0xB0, 64, 127}, {0, 0xE0, 127, 127}, {0, 0xB0, 1, 127}, {0.1, 0xB0, 121, 0}, {0.2, 0x90, 60, 100}, {0.4, 0x80, 60, 0}}, 1.0);
    CHECK_EQ(rig.engine->soundingVoices(), 0);
    const auto x = rig.play({{0, 0x90, 60, 100}}, 2.0).left;
    CHECK_NEAR(1200 * std::log2(peakFrequency(x, 44100, noteHz(60)) / noteHz(60)), 0, 1);
}

TEST(Midi, masterTuneAndVolume) {
    EngineRig rig;
    sines(rig, 50);
    const double plain = rms(rig.play({{0, 0x90, 60, 100}, {0.9, 0x80, 60, 0}}, 1.5).left, 4410, 30000);
    rig.set(ParamId::master_volume, -12);
    rig.set(ParamId::master_tune, 50);
    const auto x = rig.play({{0.5, 0x90, 60, 100}}, 3.0).left;
    CHECK_NEAR(db(rms(x, 44100) / plain), -12, 0.1);
    CHECK_NEAR(1200 * std::log2(peakFrequency(x, 44100, noteHz(60.5)) / noteHz(60.5)), 0, 1);
}

TEST(Midi, fastRepeatsAndStealingDoNotClick) {
    {
        EngineRig rig;
        sines(rig, 60);
        rig.set(ParamId::env1_attack, 15);
        Events e;
        for (int i = 0; i < 20; ++i) { on(e, 0.1 + 0.05 * i, {33}); off(e, 0.13 + 0.05 * i, {33}); }
        const auto x = rig.play(e, 1.5).left;
        CHECK_MSG(clickDb(x, 44100, 0.05, 1.4) < -60, std::to_string(clickDb(x, 44100, 0.05, 1.4)));
    }
    {
        EngineRig rig;
        sines(rig, 2000);
        rig.set(ParamId::env1_attack, 15);
        Events e;
        for (int i = 0; i < 60; ++i) on(e, 0.05 * i, {28 + i % 20});
        const auto x = rig.play(e, 3.2).left;
        CHECK_MSG(clickDb(x, 44100, 0.0, 3.2) < -50, std::to_string(clickDb(x, 44100, 0.0, 3.2)));
    }
}

TEST(Midi, outputDoesNotDependOnBlockSize) {
    Events e;
    for (int i = 0; i < 30; ++i) { on(e, 0.0137 * i, {40 + i * 7 % 40}, 60 + i); off(e, 0.0137 * i + 0.0131, {40 + i * 7 % 40}); }
    e.push_back({0.42, 0xE0, 3, 90});
    Signal reference;
    for (int block : {512, 1, 37, 64, 2048}) {
        EngineRig rig;
        rig.set(ParamId::noise_level, -20);
        rig.set(ParamId::delay_mix, 30);
        rig.set(ParamId::delay_time, 60);
        rig.set(ParamId::reverb_mix, 30);
        rig.set(ParamId::osc_a_unison, 10);
        const auto x = rig.play(e, 0.6, block).left;
        if (reference.empty()) reference = x;
        CHECK_MSG(x == reference, std::to_string(block));
    }
}

TEST(Midi, randomPlayingAlwaysEnds) {
    for (unsigned seed = 1; seed <= 6; ++seed) {
        unsigned state = seed;
        const auto random = [&](int n) { state = state * 1664525u + 1013904223u; return (int) ((state >> 10) % (unsigned) n); };
        EngineRig rig(seed % 2 ? 44100 : 48000);
        rig.set(ParamId::env1_release, 300);
        Events e;
        double t = 0;
        std::vector<int> held;
        for (int i = 0; i < 1500; ++i) {
            t += random(12) / 1000.0;
            if (random(2) || held.empty()) {
                const int n = 30 + random(60);
                on(e, t, {n}, 1 + random(127));
                held.push_back(n);
            } else {
                const auto k = (size_t) random((int) held.size());
                off(e, t, {held[k]});
                held.erase(held.begin() + (long) k);
            }
            if (random(20) == 0) e.push_back({t, 0xB0, 64, random(2) * 127});
            if (random(20) == 0) e.push_back({t, 0xE0, random(128), random(128)});
        }
        e.push_back({t + 0.01, 0xB0, 64, 0});
        for (int n : held) off(e, t + 0.02, {n});
        const auto x = rig.play(e, t + 1.5, 256).left;
        CHECK_EQ(rig.engine->soundingVoices(), 0);
        CHECK(std::isfinite(peak(x)));
        CHECK(db(rms(x, x.size() - 8000)) < -120);
    }
}

TEST(Midi, everyChannelAndUnknownMessagesAreSafe) {
    EngineRig rig;
    sines(rig, 50);
    rig.play({{0, 0x95, 60, 100}, {0.1, 0xF8, 0, 0}, {0.1, 0xC0, 5, 0}, {0.1, 0xD0, 90, 0}, {0.1, 0xA0, 60, 90}, {0.1, 0x12, 60, 1}}, 0.3);
    CHECK_EQ(rig.engine->soundingVoices(), 1);
    rig.play({{0, 0x85, 60, 0}}, 0.5);
    CHECK_EQ(rig.engine->soundingVoices(), 0);
}

TEST(Midi, floodOfEventsLosesNothing) {
    EngineRig rig;
    sines(rig, 20);
    Events e;
    for (int i = 0; i < 3000; ++i) e.push_back({0.1, 0xB0, 1, i % 128});
    on(e, 0.1, {60, 64, 67});
    for (int i = 0; i < 3000; ++i) e.push_back({0.1, 0xE0, 0, 64});
    off(e, 0.1, {64});
    rig.play(e, 0.4);
    CHECK_EQ(rig.engine->soundingVoices(), 2);
    CHECK(rig.engine->isSounding(60) && rig.engine->isSounding(67));
}
