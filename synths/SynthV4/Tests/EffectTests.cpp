#include "Delay.h"
#include "EngineRig.h"
#include "Limiter.h"
#include "ParamCodec.h"
#include "Reverb.h"
#include "TestFramework.h"
#include "UiState.h"
#include <atomic>
#include <cstdlib>
#include <thread>

using namespace ssv4;
using namespace analysis;

namespace {

using P = ParamId;

unsigned gState = 1;
float noise() { gState = gState * 1664525u + 1013904223u; return (float) (gState >> 8) / 8388608.0f - 1.0f; }

template <class Fx, class... Args> void run(Fx& fx, Signal& l, Signal& r, Args... args) {
    for (size_t i = 0; i < l.size(); i += 16) fx.process(&l[i], &r[i], (int) std::min<size_t>(16, l.size() - i), args...);
}

// Time to fall by 60 dB around 700 Hz, extrapolated from the -5..-35 dB part of the backward-integrated energy.
double rt60(Signal x, double sr) {
    double low1 = 0, low2 = 0;
    for (auto& v : x) { low1 += 0.14 * (v - low1); low2 += 0.05 * (low1 - low2); v = (float) (low1 - low2); }
    std::vector<double> e(x.size() + 1);
    for (size_t i = x.size(); i-- > 0;) e[i] = e[i + 1] + (double) x[i] * x[i];
    size_t a = 0, b = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double level = 10 * std::log10(e[i] / e[0] + 1e-30);
        if (a == 0 && level < -5) a = i;
        if (level < -35) { b = i; break; }
    }
    return b == 0 ? 1e9 : 2.0 * (double) (b - a) / sr;
}

std::pair<Signal, Signal> reverbImpulse(double sr, float decay, float tone, double seconds) {
    Reverb fx;
    fx.prepare(sr);
    Signal l((size_t) (seconds * sr)), r(l.size());
    l[0] = r[0] = 1.0f;
    run(fx, l, r, decay, tone, 1.0f);
    return {l, r};
}

double highShare(const Signal& x) { // the part of the energy above 4 kHz
    std::vector<std::complex<double>> a(131072);
    std::copy(x.begin(), x.end(), a.begin());
    fft(a);
    double high = 0, all = 0;
    for (size_t k = 0; k < a.size() / 2; ++k) { all += std::norm(a[k]); if ((double) k * 44100 / 131072 > 4000) high += std::norm(a[k]); }
    return high / all;
}

void shortSine(EngineRig& rig) {
    rig.set(P::osc_a_position, 0);
    rig.set(P::env1_sustain, 100);
    rig.set(P::env1_release, 20);
}

} // namespace

TEST(Delay, echoesArriveOnTime) {
    for (double sr : {44100.0, 96000.0})
        for (float ms : {20.0f, 375.0f, 2000.0f}) {
            Delay fx;
            fx.prepare(sr);
            Signal l((size_t) (sr * 4.2)), r(l.size());
            l[0] = 1.0f;
            run(fx, l, r, ms, 0.5f, 0.5f);
            CHECK_EQ(l[0], 1.0f);
            const auto d = (size_t) std::lround(ms * sr / 1000.0);
            for (size_t n : {1, 2}) {
                size_t best = d * n - 5;
                for (size_t i = best; i < d * n + 20 && i < l.size(); ++i) if (std::abs(l[i]) > std::abs(l[best])) best = i;
                CHECK_MSG(best >= d * n && best <= d * n + 2, std::to_string(ms) + " " + std::to_string((double) best - (double) (d * n)));
            }
            CHECK(peak(r) <= 0.0);
        }
}

TEST(Delay, feedbackSetsTheDecay) {
    for (float feedback : {0.0f, 0.3f, 0.6f, 0.9f}) {
        Delay fx;
        fx.prepare(44100);
        Signal l(44100 * 3), r(l.size());
        for (size_t i = 0; i < 4410; ++i) l[i] = r[i] = (float) std::sin(2 * kPi * 500 * (double) i / 44100);
        run(fx, l, r, 500.0f, feedback, 0.5f);
        const double first = rms(l, 22050 + 400, 22050 + 4000), second = rms(l, 44100 + 400, 44100 + 4000);
        CHECK_NEAR(second / first, feedback, 0.03);
    }
}

TEST(Delay, movingTheTimeDoesNotClick) {
    Delay fx;
    fx.prepare(44100);
    Signal l(44100 * 2), r(l.size());
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.5f * (float) std::sin(2 * kPi * 110 * (double) i / 44100);
    for (size_t i = 0; i < l.size(); i += 16) fx.process(&l[i], &r[i], (int) std::min<size_t>(16, l.size() - i), 200.0f + (float) ((i / 4000) % 7) * 91.0f, 0.4f, 0.5f);
    float jump = 0;
    for (size_t i = 1; i < l.size(); ++i) jump = std::max(jump, std::abs(l[i] - l[i - 1]));
    CHECK_MSG(jump < 0.04f, std::to_string(jump)); // the sine itself moves 0.008 per sample, times echoes
}

TEST(Reverb, decayTimeIsReal) {
    double last = 0;
    for (float decay : {0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f}) {
        const double t = rt60(reverbImpulse(44100, decay, 16000, std::min(12.0, decay * 1.5 + 0.5)).first, 44100);
        CHECK_MSG(std::abs(t / decay - 1) < 0.2, std::to_string(decay) + " " + std::to_string(t));
        CHECK(t > last * 1.3);
        last = t;
    }
    CHECK_NEAR(rt60(reverbImpulse(96000, 2, 16000, 3.5).first, 96000), 2, 0.4);
}

TEST(Reverb, toneRemovesHighs) {
    double last = 1;
    for (float tone : {16000.0f, 6000.0f, 2500.0f, 1000.0f}) {
        const double share = highShare(reverbImpulse(44100, 2, tone, 2).first);
        CHECK_MSG(share < last * 0.75, std::to_string(tone) + " " + std::to_string(share));
        last = share;
    }
}

TEST(Reverb, isDenseAndWide) {
    const auto [l, r] = reverbImpulse(44100, 3, 16000, 2);
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = 4410; i < l.size(); ++i) { lr += (double) l[i] * r[i]; ll += (double) l[i] * l[i]; rr += (double) r[i] * r[i]; }
    CHECK_MSG(std::abs(lr / std::sqrt(ll * rr)) < 0.25, std::to_string(lr / std::sqrt(ll * rr)));
    CHECK_NEAR(db(std::sqrt(ll / rr)), 0, 1);
    // A metallic or fluttering tail has far larger peaks than smooth noise.
    for (size_t from = 13230; from < 80000; from += 8820) {
        double top = 0;
        for (size_t i = from; i < from + 4410; ++i) top = std::max(top, (double) std::abs(l[i]));
        CHECK_MSG(top / rms(l, from, from + 4410) < 5.5, std::to_string(top / rms(l, from, from + 4410)));
    }
}

TEST(Reverb, levelStaysUsableAcrossDecays) {
    double low = 1e9, high = -1e9;
    for (float decay : {0.2f, 1.0f, 3.0f, 10.0f}) {
        Reverb fx;
        fx.prepare(44100);
        Signal l((size_t) (44100 * std::min(10.0f, 1 + decay))), r(l.size());
        gState = 1;
        for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.2f * noise();
        const double dry = rms(l);
        run(fx, l, r, decay, 16000.0f, 1.0f);
        const double level = db(rms(l, l.size() - 22050) / dry);
        if (std::getenv("SSV4_PRINT")) std::printf("  decay %.1f: %.1f dB\n", decay, level);
        low = std::min(low, level);
        high = std::max(high, level);
    }
    CHECK_MSG(high - low < 8 && high < 3 && low > -12, std::to_string(low) + " " + std::to_string(high));
}

TEST(Limiter, neverExceedsTheCeiling) {
    for (double sr : {44100.0, 96000.0}) {
        Limiter fx;
        fx.prepare(sr);
        Signal l(200000), r(l.size());
        gState = 3;
        for (size_t i = 0; i < l.size(); ++i) {
            const float g = (i / 9000) % 3 == 0 ? 0.3f : (i / 9000) % 3 == 1 ? 4.0f : 30.0f;
            l[i] = g * noise();
            r[i] = i % 5000 == 0 ? 100.0f : 0.1f * noise();
        }
        run(fx, l, r);
        const double top = std::max(peak(l), peak(r));
        CHECK_MSG(db(top) <= -0.299 && db(top) > -0.6, std::to_string(db(top)));
    }
}

TEST(Limiter, isTransparentBelowTheCeiling) {
    Limiter fx;
    fx.prepare(44100);
    Signal l(20000), r(l.size());
    for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.95f * noise(); r[i] = 0.95f * noise(); }
    const Signal in = l;
    run(fx, l, r);
    bool same = true;
    for (size_t i = (size_t) fx.latency(); i < l.size(); ++i) same = same && l[i] == in[i - (size_t) fx.latency()];
    CHECK(same);
}

TEST(Limiter, keepsLowNotesClean) {
    Limiter fx;
    fx.prepare(44100);
    Signal l(44100 * 2), r(l.size());
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 2.0f * (float) std::sin(2 * kPi * 100 * (double) i / 44100); // 6 dB over
    run(fx, l, r);
    const auto h = harmonics(l, 44100, 100);
    CHECK_MSG(h.levelDb(3) < -30, std::to_string(h.levelDb(3)));
}

TEST(Effects, mixZeroIsExactlyDry) {
    const auto play = [](float feedback, float decay) {
        EngineRig rig;
        rig.set(P::delay_feedback, feedback);
        rig.set(P::reverb_decay, decay);
        return rig.play({{0, 0x90, 60, 100}, {0.3, 0x80, 60, 0}}, 1.5).left;
    };
    const auto a = play(0, 0.2f);
    CHECK(a == play(90, 10));
    CHECK(db(rms(a, 44100)) < -120);
}

TEST(Effects, longestDelayStillEchoes) {
    for (double sr : {44100.0, 96000.0}) {
        EngineRig rig(sr);
        shortSine(rig);
        rig.set(P::delay_time, 2000);
        rig.set(P::delay_feedback, 60);
        rig.set(P::delay_mix, 50);
        const auto x = rig.play({{0, 0x90, 69, 100}, {0.2, 0x80, 69, 0}}, 4.4).left;
        const auto at = [&](double t) { return rms(x, (size_t) ((t + 0.05) * sr), (size_t) ((t + 0.15) * sr)); };
        CHECK_NEAR(db(at(2) / at(0)), 0, 1.5);
        CHECK_NEAR(db(at(4) / at(2)), db(0.6), 1.5);
        CHECK(db(at(1)) < -100);
    }
}

TEST(Effects, tailsDoNotOccupyVoices) {
    EngineRig rig;
    shortSine(rig);
    rig.set(P::reverb_mix, 60);
    rig.set(P::reverb_decay, 10);
    rig.set(P::delay_mix, 50);
    std::vector<MidiEvent> e;
    for (int i = 0; i < 16; ++i) { e.push_back({i * 0.02, 0x90, 50 + i, 100}); e.push_back({i * 0.02 + 0.015, 0x80, 50 + i, 0}); }
    const auto x = rig.play(e, 1.0).left;
    CHECK_EQ(rig.engine->soundingVoices(), 0);
    CHECK(db(rms(x, 35000)) > -60);
}

TEST(Effects, allSoundOffClearsTheTailWithoutAClick) {
    EngineRig rig;
    shortSine(rig);
    rig.set(P::reverb_mix, 60);
    rig.set(P::reverb_decay, 10);
    rig.set(P::delay_mix, 50);
    const auto x = rig.play({{0, 0x90, 40, 127}, {0.5, 0xB0, 120, 0}}, 3.0).left;
    CHECK_MSG(db(rms(x, 22050 + 441)) < -120, std::to_string(db(rms(x, 22050 + 441))));
    float jump = 0;
    for (size_t i = 22000; i < 22600; ++i) jump = std::max(jump, std::abs(x[i] - x[i - 1]));
    CHECK_MSG(jump < 0.02f, std::to_string(jump));
}

TEST(Effects, tailLengthCoversTheSound) {
    EngineRig rig;
    shortSine(rig);
    CHECK(rig.engine->tailSeconds() < 0.2);
    rig.set(P::delay_mix, 50);
    rig.set(P::delay_feedback, 50);
    rig.set(P::reverb_mix, 50);
    rig.set(P::reverb_decay, 1);
    const double tail = rig.engine->tailSeconds();
    CHECK_MSG(tail > 3 && tail < 20, std::to_string(tail));
    const auto x = rig.play({{0, 0x90, 60, 127}, {0.2, 0x80, 60, 0}}, 0.2 + tail + 0.2).left;
    CHECK_MSG(db(rms(x, x.size() - 8000)) < -60, std::to_string(db(rms(x, x.size() - 8000))));
}

TEST(Effects, outputNeverExceedsTheCeiling) {
    EngineRig rig;
    unsigned state = 11;
    const auto random = [&] { state = state * 1664525u + 1013904223u; return (float) (state >> 8) / 16777216.0f; };
    for (int patch = 0; patch < 400; ++patch) {
        for (const auto& p : kParams) rig.set(p.param, ParamCodec::toValue(p.param, random()));
        std::vector<MidiEvent> e;
        for (int i = 0; i < 6; ++i) e.push_back({0.0, 0x90, 30 + (int) (random() * 60), 127});
        e.push_back({0.09, 0xB0, 123, 0});
        const auto x = rig.play(e, 0.1);
        const double top = std::max(peak(x.left), peak(x.right));
        CHECK_MSG(std::isfinite(top) && db(top) <= -0.299, std::to_string(patch) + " " + std::to_string(db(top)));
    }
}

TEST(Effects, knobMovesDoNotClick) {
    // Jumps between two settings; `still` keeps the second one, which shows the edges the waveform has by itself.
    const auto largestStep = [](P id, float low, float high, bool still) {
        EngineRig rig;
        shortSine(rig);
        rig.set(P::delay_mix, 30);
        rig.set(P::reverb_mix, 30);
        rig.engine->midi(0x90, 33, 100);
        Signal all;
        for (int i = 0; i < 40; ++i) {
            rig.set(id, i % 2 || still ? high : low);
            Signal l(1024), r(1024);
            rig.engine->render(l.data(), r.data(), 1024);
            all.insert(all.end(), l.begin(), l.end());
        }
        float jump = 0;
        for (size_t i = 2000; i < all.size(); ++i) jump = std::max(jump, std::abs(all[i] - all[i - 1]));
        return jump;
    };
    for (P id : {P::filter_cutoff, P::osc_a_level, P::master_volume, P::reverb_mix, P::delay_mix, P::delay_time, P::osc_a_fine, P::filter_resonance}) {
        const float jump = largestStep(id, ParamCodec::toValue(id, 0.4f), info(id).max, false);
        CHECK_MSG(jump < 0.05f, std::string(info(id).id) + " " + std::to_string(jump));
    }
    const float moving = largestStep(P::osc_a_position, 0, 33, false), still = largestStep(P::osc_a_position, 0, 33, true);
    CHECK_MSG(moving < 1.05f * still, std::to_string(moving) + " " + std::to_string(still));
}

TEST(Ui, tripleBufferNeverTears) {
    struct Block { std::array<int, 4000> v{}; };
    auto buffer = std::make_unique<TripleBuffer<Block>>();
    std::atomic<bool> done{false};
    std::atomic<int> seen{0};
    std::thread writer([&] {
        for (int n = 1; n <= 60000; ++n) {
            buffer->back().v.fill(n);
            buffer->publish();
            if (n % 1000 == 0) while (seen < n / 1000) std::this_thread::yield(); // so that the two really overlap, however busy the machine is
        }
        done = true;
    });
    int last = 0;
    bool torn = false, backwards = false;
    while (!done) {
        if (!buffer->fetch()) continue;
        const auto& v = buffer->front().v;
        ++seen;
        for (int x : v) torn = torn || x != v[0];
        backwards = backwards || v[0] < last;
        last = v[0];
    }
    writer.join();
    if (buffer->fetch()) last = buffer->front().v[0];
    CHECK(!torn && !backwards);
    CHECK_EQ(last, 60000);
}

TEST(Ui, stateShowsThePlayingSound) {
    EngineRig rig;
    rig.engine->setUiEnabled(true);
    rig.set(P::filter_cutoff, 1000);
    rig.set(P::env2_target, (float) ModTarget::cutoff);
    rig.set(P::env2_sustain, 100);
    rig.set(P::env2_amount, 40);
    rig.set(P::osc_b_level, -12);
    rig.play({{0, 0x90, 60, 127}, {0, 0x90, 64, 127}, {0.1, 0x90, 67, 127}, {0.3, 0x80, 64, 0}}, 1.0);
    CHECK(rig.engine->ui().fetch());
    const auto& s = rig.engine->ui().front();
    CHECK_EQ(s.voices, 2);
    CHECK(s.holds(60) && !s.holds(64) && s.holds(67) && !s.holds(61));
    CHECK_NEAR(std::log2(s.voice.cutoff / 1000), 2, 0.05);
    CHECK_NEAR(s.voice.env1, 0.7, 0.02);
    CHECK(s.playing);
    CHECK(peak(Signal(s.waveA.begin(), s.waveA.end())) > 0.3);
    CHECK(peak(Signal(s.waveB.begin(), s.waveB.end())) > 0.3);
    CHECK(peak(Signal(s.scope.begin(), s.scope.end())) > 0.05);
    CHECK(s.outputPeak > 0.05f && s.outputPeak < 1.0f);

    rig.play({{0, 0xB0, 123, 0}}, 1.0);
    rig.engine->ui().fetch();
    CHECK(!rig.engine->ui().front().playing);
    CHECK_EQ(rig.engine->ui().front().voices, 0);
}

TEST(Ui, watchingDoesNotChangeTheSound) {
    const auto play = [](bool watched) {
        EngineRig rig;
        rig.engine->setUiEnabled(watched);
        rig.set(P::osc_a_unison, 12);
        rig.set(P::osc_a_warp_type, (float) WarpA::fold);
        rig.set(P::osc_a_warp_amt, 40);
        rig.set(P::lfo1_target, (float) ModTarget::oscAWarp);
        rig.set(P::lfo1_amount, 30);
        return rig.play({{0, 0x90, 60, 127}, {0.1, 0x90, 67, 127}}, 0.6).left;
    };
    CHECK(play(true) == play(false));
}
