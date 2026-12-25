// Usage: SynthV4RenderSamples <output folder>   writes the listening examples
//        SynthV4RenderSamples --bench           measures processor load
#include "OscRig.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

using namespace ssv4;
using namespace analysis;

namespace {

constexpr double kRate = 44100.0;

struct Take {
    Signal left, right;
    void add(const OscRig::Output& x, double startSeconds, float gain, double fadeIn = 0.005, double fadeOut = 0.03) {
        const auto start = (size_t) (startSeconds * kRate), n = x.left.size();
        if (left.size() < start + n) { left.resize(start + n); right.resize(start + n); }
        for (size_t i = 0; i < n; ++i) {
            const double in = std::min(1.0, (double) i / (fadeIn * kRate)), out = std::min(1.0, (double) (n - i) / (fadeOut * kRate));
            left[start + i] += (float) (in * out) * gain * x.left[i];
            right[start + i] += (float) (in * out) * gain * x.right[i];
        }
    }
    double seconds() const { return (double) left.size() / kRate; }
    void write(const std::filesystem::path& path) const {
        const auto n = (std::uint32_t) left.size(), bytes = n * 6;
        std::FILE* f = std::fopen(path.string().c_str(), "wb");
        if (f == nullptr) { std::printf("yazilamadi: %s\n", path.string().c_str()); return; }
        const auto u32 = [&](std::uint32_t v) { std::fwrite(&v, 4, 1, f); };
        const auto u16 = [&](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
        std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
        u32(16); u16(1); u16(2); u32((std::uint32_t) kRate); u32((std::uint32_t) kRate * 6); u16(6); u16(24);
        std::fwrite("data", 1, 4, f); u32(bytes);
        for (size_t i = 0; i < n; ++i)
            for (float v : {left[i], right[i]}) {
                const auto s = (std::int32_t) std::lround(std::clamp(v, -1.0f, 1.0f) * 8388607.0f);
                std::fwrite(&s, 3, 1, f);
            }
        std::fclose(f);
        std::printf("%-28s %5.1f s  tepe %.1f dBFS\n", path.filename().string().c_str(), seconds(), db(std::max(peak(left), peak(right))));
    }
};

int samples(double seconds) { return (int) (seconds * kRate); }

void renderB1(const std::filesystem::path& folder) {
    OscRig rig(kRate);
    {
        Take t;
        for (int table = 0; table < WavetableBank::kTables; ++table) {
            const auto s = OscRig::settings((Table) table, 0.0f, noteHz(48));
            t.add(rig.render(s, s, samples(1.7), [](double x, auto& a, auto&) { a.position = (float) std::clamp((x - 0.1) / 1.4, 0.0, 1.0); }), table * 1.85, 0.25f);
        }
        t.write(folder / "B1_1_tablolar.wav");
    }
    {
        Take t;
        const std::pair<WarpA, float> parts[] = {{WarpA::bend, 0.5f}, {WarpA::sync, 0.5f}, {WarpA::fold, 0.0f}};
        for (int i = 0; i < 3; ++i) {
            const auto s = OscRig::settings(Table::basic, parts[i].second, noteHz(45), parts[i].first);
            t.add(rig.render(s, s, samples(4.0), [](double x, auto& a, auto&) { a.warpAmount = (float) (1.0 - std::abs(x / 2.0 - 1.0)); }), i * 4.2, 0.25f);
        }
        t.write(folder / "B1_2_warp_bend_sync_fold.wav");
    }
    {
        Take t;
        const double ratios[] = {1.0, 2.0, 3.5};
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 4; ++k) {
                const auto a = OscRig::settings(Table::basic, 0.0f, noteHz(std::initializer_list<int>{48, 55, 60, 64}.begin()[k]), WarpA::fm);
                const auto b = OscRig::settings(Table::basic, 0.0f, a.frequency * ratios[i]);
                t.add(rig.render(a, b, samples(1.0), [](double x, auto& s, auto&) { s.warpAmount = (float) (0.8 * std::exp(-4.0 * x)); }), i * 4.6 + k * 1.05, 0.3f, 0.003, 0.7);
            }
        t.write(folder / "B1_3_fm.wav");
    }
    {
        Take t;
        const float cents[] = {0.0f, 12.0f, 30.0f, 50.0f};
        for (int i = 0; i < 4; ++i)
            for (int note : {45, 52, 57, 60, 64}) {
                auto s = OscRig::settings(Table::basic, 0.5f, noteHz(note));
                s.unisonCents = cents[i];
                t.add(rig.render(s, s, samples(2.5)), i * 2.7, 0.12f);
            }
        t.write(folder / "B1_4_unison_0_12_30_50.wav");
    }
    {
        Take t;
        for (int i = 0; i < 5; ++i) {
            const auto s = OscRig::settings(Table::basic, 0.5f, noteHz(60 + 12 * i));
            t.add(rig.render(s, s, samples(0.7)), i * 0.8, 0.2f);
        }
        const auto s = OscRig::settings(Table::basic, 0.5f, noteHz(36));
        t.add(rig.render(s, s, samples(6.0), [](double x, auto& a, auto&) { a.frequency = (float) noteHz(36 + 12 * x); }), 4.2, 0.2f);
        t.write(folder / "B1_5_tiz_notalar_ve_glide.wav");
    }
}

void bench() {
    const auto& bank = WavetableBank::shared();
    struct Voice { Oscillator a, b; };
    const auto run = [&](const char* name, float cents, WarpA warpA, WarpA warpB, bool moving, int lowest) {
        std::vector<Voice> voices(16);
        auto work = std::make_unique<CycleWorkspace>();
        for (auto& v : voices) { v.a.prepare(kRate, bank); v.b.prepare(kRate, bank); }
        float l[kControlTick], r[kControlTick], fm[kControlTick];
        const int ticks = (int) (2.0 * kRate * kOversampling / kControlTick);
        const auto start = std::chrono::steady_clock::now();
        volatile float sink = 0;
        for (int t = 0; t < ticks; ++t) {
            std::memset(l, 0, sizeof l);
            std::memset(r, 0, sizeof r);
            const float wave = moving ? 0.5f + 0.4f * std::sin((float) t * 0.02f) : 0.5f;
            for (size_t i = 0; i < voices.size(); ++i) {
                auto a = OscRig::settings(Table::basic, wave, noteHz(lowest + 3 * (int) i), warpA, wave);
                auto b = OscRig::settings(Table::vocal, wave, noteHz(lowest + 3 * (int) i), warpB, wave);
                a.unisonCents = b.unisonCents = cents;
                const bool useFm = warpA == WarpA::fm;
                voices[i].b.control(b, *work, useFm);
                if (useFm) voices[i].b.renderModulator(fm, kControlTick);
                voices[i].a.control(a, *work, false, useFm ? &voices[i].b : nullptr);
                voices[i].a.render(l, r, kControlTick, useFm ? fm : nullptr);
                voices[i].b.render(l, r, kControlTick, nullptr);
            }
            sink = sink + l[0];
        }
        const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("%-52s %%%.1f\n", name, 100.0 * used / 2.0);
    };
    std::printf("16 ses, A ve B birlikte, 44,1 kHz, tek cekirdegin yuzdesi:\n");
    run("sade", 0, WarpA::off, WarpA::off, false, 36);
    run("unison", 20, WarpA::off, WarpA::off, false, 36);
    run("unison, position hareketli", 20, WarpA::off, WarpA::off, true, 36);
    run("unison, sync + fold, hepsi hareketli", 20, WarpA::sync, WarpA::fold, true, 36);
    run("unison, FM, hepsi hareketli", 20, WarpA::fm, WarpA::fold, true, 36);
    run("en agir: C0'dan baslayan sesler, sync + fold", 20, WarpA::sync, WarpA::fold, true, 12);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("kullanim: %s <klasor> | --bench\n", argv[0]); return 1; }
    if (std::strcmp(argv[1], "--bench") == 0) { bench(); return 0; }
    std::filesystem::create_directories(argv[1]);
    renderB1(argv[1]);
    return 0;
}
