#include "Analysis.h"
#include "Decimator.h"
#include "Filter.h"
#include "SourceMixer.h"
#include "TestFramework.h"
#include <functional>
#include <memory>

using namespace ssv4;
using namespace analysis;

namespace {

constexpr FilterType kActive[] = {FilterType::lp12, FilterType::lp24, FilterType::hp12, FilterType::bp12, FilterType::notch};

// Loudness as in ITU-R BS.1770: the published 48 kHz K-weighting filters followed by RMS.
double loudness(const Signal& x) {
    const auto biquad = [](const Signal& in, double b0, double b1, double b2, double a1, double a2) {
        Signal out(in.size());
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (size_t i = 0; i < in.size(); ++i) {
            const double y = b0 * in[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = in[i]; y2 = y1; y1 = y;
            out[i] = (float) y;
        }
        return out;
    };
    const auto shelf = biquad(x, 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585);
    return db(rms(biquad(shelf, 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621), 4800));
}

struct MixRig {
    explicit MixRig(double sr) : rate(sr), work(std::make_unique<CycleWorkspace>()), mixer(std::make_unique<SourceMixer>()) {
        colors.prepare(sr);
        mixer->prepare(sr, WavetableBank::shared());
        decimator.prepare();
    }
    struct Stereo { Signal left, right; };
    Stereo render(SourceSettings s, int n, const std::function<void(double, SourceSettings&)>& update = {}, std::uint32_t seed = 1) {
        constexpr int base = kControlTick / kOversampling;
        Stereo out;
        out.left.resize((size_t) n);
        out.right.resize((size_t) n);
        mixer->start(seed, 0);
        decimator.reset();
        for (int pos = 0; pos + base <= n; pos += base) {
            if (update) update(pos / rate, s);
            float l[kControlTick] = {}, r[kControlTick] = {};
            mixer->control(s, *work);
            mixer->render(l, r, kControlTick);
            decimator.process(l, r, &out.left[(size_t) pos], &out.right[(size_t) pos], base);
        }
        return out;
    }
    SourceSettings silent() const {
        SourceSettings s;
        s.a.position = s.b.position = 0.5f;
        s.a.frequency = (float) noteHz(57);
        s.b.frequency = (float) noteHz(64);
        s.noise = colors.at(0.5f);
        return s;
    }
    double rate;
    NoiseColors colors;
    std::unique_ptr<CycleWorkspace> work;
    std::unique_ptr<SourceMixer> mixer;
    Decimator decimator;
};

// Magnitude response in dB, measured from the impulse response at the oversampled rate.
struct Response {
    std::vector<double> db;
    double bin;
    double at(double hz) const { return db[(size_t) std::lround(hz / bin)]; }
};
Response response(FilterType type, float cutoff, float resonance, double rate = 88200) {
    constexpr size_t n = 1 << 17;
    Filter f;
    f.prepare(rate);
    f.control({type, cutoff, resonance, 0.0f}, true);
    Signal l(n), r(n);
    l[0] = r[0] = 1.0f;
    for (size_t i = 0; i < n; i += kControlTick) {
        f.control({type, cutoff, resonance, 0.0f}, false);
        f.process(&l[i], &r[i], kControlTick);
    }
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < n; ++i) a[i] = l[i];
    fft(a);
    Response out{{}, rate / (double) n};
    for (size_t k = 0; k <= n / 2; ++k) out.db.push_back(db(std::abs(a[k])));
    return out;
}

} // namespace

TEST(Mixer, levelZeroIsSilent) {
    MixRig rig(44100);
    auto both = rig.silent();
    both.gainA = both.gainB = 0.5f;
    const double loud = rms(rig.render(both, 88200).left);
    for (int source = 0; source < 3; ++source) {
        auto alone = rig.silent();
        (source == 0 ? alone.gainA : source == 1 ? alone.gainB : alone.gainNoise) = 0.5f;
        const auto x = rig.render(alone, 88200).left;
        CHECK(rms(x) > 0.05);
        const auto all = rig.render(rig.silent(), 44100).left;
        CHECK_MSG(db(rms(all) / loud) < -80, std::to_string(db(rms(all) / loud)));
    }
    // With A off, nothing may remain at A's own partials.
    auto onlyB = rig.silent();
    onlyB.gainB = 0.5f;
    const auto p = harmonics(rig.render(onlyB, 80000).left, 44100, onlyB.b.frequency);
    CHECK(p.inharmonicDb() < -60);
    auto onlyA = rig.silent();
    onlyA.gainA = 0.5f;
    CHECK(harmonics(rig.render(onlyA, 80000).left, 44100, onlyA.a.frequency).inharmonicDb() < -60);
}

TEST(Mixer, levelsAreIndependent) {
    MixRig rig(44100);
    const auto energyAt = [&](float gainA, float gainB, double hz) {
        auto s = rig.silent();
        s.a.position = s.b.position = 0.0f;
        s.gainA = gainA;
        s.gainB = gainB;
        return harmonics(rig.render(s, 80000).left, 44100, hz).energy[1];
    };
    const double a = noteHz(57), b = noteHz(64);
    CHECK_NEAR(dbPower(energyAt(0.9f, 0.3f, a) / energyAt(0.3f, 0.9f, a)), 9.54, 0.1);
    CHECK_NEAR(dbPower(energyAt(0.9f, 0.3f, b) / energyAt(0.3f, 0.9f, b)), -9.54, 0.1);
}

TEST(Mixer, fmHearsSilentB) {
    MixRig rig(44100);
    auto s = rig.silent();
    s.a.position = s.b.position = 0.0f;
    s.b.frequency = s.a.frequency * 2.0f;
    s.gainA = 0.5f;
    const auto dry = harmonics(rig.render(s, 80000).left, 44100, s.a.frequency);
    s.a.warp = WarpA::fm;
    s.a.warpAmount = 0.5f;
    const auto wet = harmonics(rig.render(s, 80000).left, 44100, s.a.frequency);
    CHECK(dry.levelDb(3) < -60);
    CHECK(wet.levelDb(3) > -20);
}

TEST(Mixer, levelMovesDoNotClick) {
    MixRig rig(44100);
    auto s = rig.silent();
    s.a.position = 0.0f;
    s.a.frequency = 110.0f;
    s.gainA = 0.5f;
    const auto x = rig.render(s, 16384, [](double t, SourceSettings& m) { m.gainA = t > 0.15 ? 0.0f : 0.5f; }).left;
    double step = 0;
    for (size_t i = 1; i < x.size(); ++i) step = std::max(step, (double) std::abs(x[i] - x[i - 1]));
    CHECK_MSG(step < 0.03, std::to_string(step));
}

TEST(Noise, colorsHaveEqualLoudness) {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        MixRig rig(sr);
        double lo = 1e9, hi = -1e9;
        for (float color : {0.0f, 0.1f, 0.25f, 0.4f, 0.5f, 0.6f, 0.75f, 0.9f, 1.0f}) {
            auto s = rig.silent();
            s.noise = rig.colors.at(color);
            s.gainNoise = 1.0f;
            const auto x = rig.render(s, (int) sr * 6).left;
            CHECK(std::isfinite(peak(x)) && peak(x) < 6.0);
            if (sr != 48000.0) continue;
            const double l = loudness(x);
            lo = std::min(lo, l);
            hi = std::max(hi, l);
        }
        if (sr == 48000.0) CHECK_MSG(hi - lo < 1.0, std::to_string(hi - lo));
    }
}

TEST(Noise, colorTiltsTheSpectrum) {
    MixRig rig(44100);
    double last = -1e9;
    for (float color : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        auto s = rig.silent();
        s.noise = rig.colors.at(color);
        s.gainNoise = 1.0f;
        const auto p = power(rig.render(s, 80000).left, 1 << 16);
        double low = 0, high = 0;
        for (size_t k = 30; k < p.size(); ++k) ((double) k * 44100 / 65536 < 1000 ? low : high) += p[k];
        const double tilt = dbPower(high / low);
        CHECK_MSG(tilt > last + 2.0, std::to_string(tilt));
        last = tilt;
    }
}

TEST(Noise, isNeverClipped) {
    MixRig rig(44100);
    auto s = rig.silent();
    s.gainNoise = 1.0f;
    const auto loud = rig.render(s, 44100).left;
    s.gainNoise = 0.1f;
    const auto quiet = rig.render(s, 44100).left;
    double error = 0;
    for (size_t i = 0; i < loud.size(); ++i) error = std::max(error, (double) std::abs(loud[i] - 10.0f * quiet[i]));
    CHECK_MSG(error < 1e-4, std::to_string(error));
}

TEST(Noise, stereoAndRepeatable) {
    MixRig rig(44100);
    auto s = rig.silent();
    s.gainNoise = 0.5f;
    const auto x = rig.render(s, 44100, {}, 5), again = rig.render(s, 44100, {}, 5), other = rig.render(s, 44100, {}, 6);
    CHECK(x.left == again.left);
    double lr = 0, voices = 0;
    for (size_t i = 0; i < x.left.size(); ++i) { lr += x.left[i] * x.right[i]; voices += x.left[i] * other.left[i]; }
    const double e = rms(x.left) * rms(x.left) * 44100;
    CHECK(std::abs(lr / e) < 0.05);
    CHECK(std::abs(voices / e) < 0.05);
}

TEST(Filter, cutoffAndSlope) {
    for (float fc : {100.0f, 1000.0f, 5000.0f}) {
        const auto lp12 = response(FilterType::lp12, fc, 0), lp24 = response(FilterType::lp24, fc, 0), hp = response(FilterType::hp12, fc, 0);
        CHECK_NEAR(lp12.at(fc), -3.0, 0.3);
        CHECK_NEAR(lp24.at(fc), -3.0, 0.3);
        CHECK_NEAR(hp.at(fc), -3.0, 0.3);
        CHECK_NEAR(lp12.at(fc / 8), 0.0, 0.1);
        CHECK_NEAR(hp.at(fc * 4), 0.0, 0.3);
        CHECK_NEAR(lp12.at(fc * 2) - lp12.at(fc * 4), 12.0, 2.5);
        CHECK_NEAR(lp24.at(fc * 2) - lp24.at(fc * 4), 24.0, 5.0);
        CHECK_NEAR(response(FilterType::bp12, fc, 0).at(fc), 0.0, 0.3);
        CHECK(response(FilterType::notch, fc, 0).at(fc) < -30);
    }
}

TEST(Filter, resonanceAlwaysNarrowsTheBand) {
    for (auto type : kActive) {
        double last = 1e9;
        for (float res : {0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f}) {
            const auto r = response(type, 1000.0f, res);
            const bool notch = type == FilterType::notch;
            double top = -1e9, width = 0;
            for (double f = 20; f < 20000; f *= 1.002) top = std::max(top, r.at(f));
            for (double f = 20; f < 20000; f *= 1.002) if (notch ? r.at(f) < top - 3.0 : r.at(f) > top - 3.0) width += std::log2(1.002);
            CHECK_MSG(width < last * 0.97, std::string(kFilterTypeNames[(int) type]) + " res " + std::to_string(res) + ": " + std::to_string(width) + " oktav");
            last = width;
        }
    }
}

TEST(Filter, offAndZeroDriveAreTransparent) {
    Filter f;
    f.prepare(88200);
    Signal l(4096), r(4096);
    for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) std::sin(0.05 * (double) i); r[i] = -0.5f * l[i]; }
    const auto l0 = l, r0 = r;
    f.control({FilterType::off, 300.0f, 1.0f, 24.0f}, true);
    for (size_t i = 0; i < l.size(); i += kControlTick) f.process(&l[i], &r[i], kControlTick);
    CHECK(l == l0 && r == r0);

    const auto run = [&](float gain) {
        Filter g;
        g.prepare(88200);
        g.control({FilterType::lp24, 1000.0f, 0.5f, 0.0f}, true);
        Signal a(4096), b(4096);
        for (size_t i = 0; i < a.size(); ++i) a[i] = b[i] = gain * l0[i];
        for (size_t i = 0; i < a.size(); i += kControlTick) g.process(&a[i], &b[i], kControlTick);
        return a;
    };
    const auto quiet = run(0.25f), loud = run(4.0f);
    double error = 0;
    for (size_t i = 0; i < loud.size(); ++i) error = std::max(error, (double) std::abs(loud[i] - 16.0f * quiet[i]));
    CHECK_MSG(error < 1e-3, std::to_string(error));
}

TEST(Filter, defaultPatchIsOpen) {
    const auto r = response(FilterType::lp24, 20000.0f, 0.0f);
    for (double f : {50.0, 1000.0, 5000.0, 10000.0}) CHECK_NEAR(r.at(f), 0.0, 0.2);
}

TEST(Filter, stableUnderFastCutoffMotion) {
    unsigned seed = 3;
    const auto random = [&] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / (float) (1 << 24); };
    for (auto type : kActive)
        for (float drive : {0.0f, 24.0f}) {
            Filter f;
            f.prepare(88200);
            f.control({type, 1000.0f, 1.0f, drive}, true);
            double top = 0;
            for (int t = 0; t < 20000; ++t) {
                Signal l(kControlTick), r(kControlTick);
                for (auto& v : l) v = random() - 0.5f;
                r = l;
                f.control({type, 20.0f * std::pow(1000.0f, random()), 1.0f, drive}, false);
                f.process(l.data(), r.data(), kControlTick);
                top = std::max(top, peak(l));
            }
            CHECK_MSG(std::isfinite(top) && top < 40.0, std::string(kFilterTypeNames[(int) type]) + " " + std::to_string(top));
            Signal l(kControlTick), r(kControlTick);
            for (int t = 0; t < 3000; ++t) {
                l.assign(kControlTick, 0.0f);
                r = l;
                f.process(l.data(), r.data(), kControlTick);
            }
            CHECK(peak(l) < 1e-4);
        }
}

TEST(Filter, typeAndDriveChangesDoNotClick) {
    const auto worst = [](const std::function<void(int, FilterSettings&)>& change) {
        Filter f;
        f.prepare(88200);
        FilterSettings s{FilterType::lp12, 2000.0f, 0.2f, 0.0f};
        f.control(s, true);
        Signal x;
        for (int t = 0; t < 600; ++t) {
            float l[kControlTick], r[kControlTick];
            for (int i = 0; i < kControlTick; ++i) l[i] = r[i] = 0.5f * (float) std::sin(2 * kPi * 110.0 * (t * kControlTick + i) / 88200.0);
            change(t, s);
            f.control(s, false);
            f.process(l, r, kControlTick);
            x.insert(x.end(), l, l + kControlTick);
        }
        double step = 0;
        for (size_t i = 6000; i < x.size(); ++i) step = std::max(step, (double) std::abs(x[i] - x[i - 1]));
        return step;
    };
    const double steady = worst([](int, FilterSettings&) {});
    for (auto type : {FilterType::off, FilterType::lp24, FilterType::hp12, FilterType::bp12, FilterType::notch}) {
        const double d = worst([&](int t, FilterSettings& s) { if (t > 300) s.type = type; });
        CHECK_MSG(d < steady * 2.0, std::string(kFilterTypeNames[(int) type]) + " " + std::to_string(d / steady));
    }
    CHECK(worst([](int t, FilterSettings& s) { if (t > 300) s.drive = 6.0f; }) < steady * 3.0);
}

TEST(Filter, driveKeepsLoudnessAndAddsHarmonics) {
    OscSettings osc;
    osc.position = 0.0f;
    osc.frequency = (float) noteHz(60);
    double lastThird = -200, reference = 0;
    for (float drive : {0.0f, 6.0f, 12.0f, 18.0f, 24.0f}) {
        MixRig rig(44100);
        auto s = rig.silent();
        s.a = osc;
        s.gainA = 0.5f;
        rig.mixer->start(1, 0);
        Filter f;
        f.prepare(88200);
        f.control({FilterType::lp12, 20000.0f, 0.0f, drive}, true);
        Signal out(80000);
        for (size_t pos = 0; pos + 16 <= out.size(); pos += 16) {
            float l[kControlTick] = {}, r[kControlTick] = {}, unused[16];
            rig.mixer->control(s, *rig.work);
            rig.mixer->render(l, r, kControlTick);
            f.control({FilterType::lp12, 20000.0f, 0.0f, drive}, false);
            f.process(l, r, kControlTick);
            rig.decimator.process(l, r, &out[pos], unused, 16);
        }
        const auto h = harmonics(out, 44100, osc.frequency);
        CHECK_MSG(h.inharmonicDb() < -40, std::to_string(h.inharmonicDb()));
        if (drive == 0.0f) reference = rms(out, 4096);
        CHECK_MSG(std::abs(db(rms(out, 4096) / reference)) < 3.0, std::to_string(db(rms(out, 4096) / reference)));
        CHECK_MSG(h.levelDb(3) > lastThird, std::to_string(h.levelDb(3)));
        lastThird = h.levelDb(3);
    }
}

TEST(Filter, doesNotAllocate) {
    MixRig rig(44100);
    Filter f;
    f.prepare(88200);
    int seen = 0;
    {
        test::AllocationCounter counter;
        rig.mixer->start(1, 0);
        for (int t = 0; t < 500; ++t) {
            float l[kControlTick] = {}, r[kControlTick] = {};
            auto s = rig.silent();
            s.gainA = s.gainB = s.gainNoise = 0.3f;
            s.noise = rig.colors.at((float) (t % 100) / 100.0f);
            rig.mixer->control(s, *rig.work);
            rig.mixer->render(l, r, kControlTick);
            f.control({(FilterType) (t / 50 % 6), 100.0f + (float) t, 0.5f, 12.0f}, t == 0);
            f.process(l, r, kControlTick);
        }
        seen = counter.count();
    }
    CHECK_EQ(seen, 0);
}
