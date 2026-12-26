// Usage: SynthV4RenderSamples <output folder>   writes the listening examples
//        SynthV4RenderSamples --bench           measures processor load
#include "Characters.h"
#include "Filter.h"
#include "OscRig.h"
#include "SourceMixer.h"
#include "EngineRig.h"
#include "Presets.gen.h"
#include <map>
#include "VoiceRig.h"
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

void renderB2(const std::filesystem::path& folder) {
    const auto& bank = WavetableBank::shared();
    auto work = std::make_unique<CycleWorkspace>();
    NoiseColors colors;
    colors.prepare(kRate);
    const auto run = [&](double seconds, const std::function<void(double, SourceSettings&, FilterSettings&)>& update) {
        auto mixer = std::make_unique<SourceMixer>();
        mixer->prepare(kRate, bank);
        Filter filter;
        filter.prepare(kRate * kOversampling);
        Decimator decimator;
        decimator.prepare();
        OscRig::Output out;
        constexpr int base = kControlTick / kOversampling;
        const int n = samples(seconds) / base * base;
        out.left.resize((size_t) n);
        out.right.resize((size_t) n);
        SourceSettings s;
        s.a.position = s.b.position = 0.5f;
        s.a.frequency = s.b.frequency = (float) noteHz(36);
        FilterSettings f;
        for (int pos = 0; pos < n; pos += base) {
            float l[kControlTick], r[kControlTick];
            update(pos / kRate / seconds, s, f);
            s.noise = colors.at(s.b.position);
            mixer->control(s, *work);
            mixer->render(l, r, kControlTick);
            filter.control(f, pos == 0);
            filter.process(l, r, kControlTick);
            decimator.process(l, r, &out.left[(size_t) pos], &out.right[(size_t) pos], base);
        }
        return out;
    };
    const auto sweep = [](double x) { return (float) (60.0 * std::pow(200.0, 1.0 - std::abs(2.0 * x - 1.0))); };
    {
        Take t;
        t.add(run(6.0, [](double x, auto& s, auto& f) { s.gainNoise = 0.4f; s.b.position = (float) x; f.type = FilterType::off; }), 0, 0.4f);
        t.write(folder / "B2_1_noise_koyudan_parlaga.wav");
    }
    {
        Take t;
        for (int i = 1; i <= 5; ++i)
            t.add(run(3.0, [&](double x, auto& s, auto& f) { s.gainA = 0.5f; s.a.unisonCents = 12.0f; f = {(FilterType) i, sweep(x), 0.55f, 0.0f}; }), (i - 1) * 3.15, 0.35f);
        t.write(folder / "B2_2_filtre_tipleri.wav");
    }
    {
        Take t;
        const float resonances[] = {0.0f, 0.35f, 0.7f, 1.0f};
        for (int i = 0; i < 4; ++i)
            t.add(run(2.5, [&](double x, auto& s, auto& f) { s.gainA = 0.5f; f = {FilterType::lp24, sweep(x), resonances[i], 0.0f}; }), i * 2.65, 0.35f);
        t.write(folder / "B2_3_rezonans_0_35_70_100.wav");
    }
    {
        Take t;
        t.add(run(6.0, [](double x, auto& s, auto& f) { s.gainA = 0.35f; s.gainB = 0.35f; s.b.frequency = s.a.frequency * 1.004f; f = {FilterType::lp24, 900.0f, 0.4f, (float) (24.0 * x)}; }), 0, 0.4f);
        t.write(folder / "B2_4_drive_0_24.wav");
    }
}

using Patch = std::initializer_list<std::pair<ParamId, float>>;

void renderB3(const std::filesystem::path& folder) {
    const auto phrase = [&](const char* name, const Patch& patch, std::initializer_list<int> notes, double hold, double total, double spacing) {
        Take t;
        double at = 0;
        for (int note : notes) {
            VoiceRig rig;
            for (const auto& [id, value] : patch) rig.set(id, value);
            const auto x = rig.play(note, hold, total);
            t.add({x.left, x.right}, at, spacing > 0.0 ? 0.6f : 0.3f, 0.0, 0.01);
            at += spacing;
        }
        t.write(folder / name);
    };
    using P = ParamId;
    phrase("B3_1_pluck_env2_cutoff.wav", {{P::filter_cutoff, 180}, {P::filter_resonance, 45}, {P::env2_decay, 350}, {P::env2_amount, 75}, {P::env1_decay, 900}, {P::env1_sustain, 0}, {P::osc_a_unison, 8}},
           {45, 57, 60, 64, 69, 64, 60, 57}, 0.3, 1.0, 0.25);
    phrase("B3_2_pad_lfo_position.wav", {{P::osc_a_table, (float) Table::vocal}, {P::osc_a_position, 40}, {P::osc_a_unison, 18}, {P::env1_attack, 700}, {P::env1_sustain, 90}, {P::env1_release, 1800},
           {P::lfo1_target, (float) ModTarget::oscAPosition}, {P::lfo1_rate, 0.35f}, {P::lfo1_amount, 35}, {P::filter_cutoff, 5000}}, {45, 52, 57, 60}, 5.0, 8.0, 0.0);
    phrase("B3_3_tremolo_ve_vibrato.wav", {{P::osc_a_table, (float) Table::organ}, {P::osc_a_position, 45}, {P::env1_sustain, 100}, {P::lfo1_rate, 5.5f}, {P::lfo1_amount, 1.2f},
           {P::lfo2_target, (float) ModTarget::level}, {P::lfo2_rate, 6}, {P::lfo2_amount, 45}}, {57, 60, 64}, 3.0, 3.5, 0.0);
    phrase("B3_4_sample_hold_cutoff.wav", {{P::osc_a_position, 100}, {P::osc_a_level, -6}, {P::filter_cutoff, 700}, {P::filter_resonance, 65}, {P::lfo1_target, (float) ModTarget::cutoff},
           {P::lfo1_shape, (float) LfoShape::sampleHold}, {P::lfo1_rate, 8}, {P::lfo1_amount, 40}, {P::env1_sustain, 100}}, {33}, 5.0, 5.5, 1.0);
}

void renderB4(const std::filesystem::path& folder) {
    using P = ParamId;
    const auto play = [&](const char* name, const Patch& patch, std::vector<MidiEvent> events, double seconds) {
        EngineRig rig;
        for (const auto& [id, value] : patch) rig.set(id, value);
        std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
        const auto x = rig.play(events, seconds);
        Take t;
        t.add({x.left, x.right}, 0.0, 1.0f, 0.0, 0.0);
        t.write(folder / name);
    };
    const auto chords = [](std::initializer_list<std::initializer_list<int>> list, double spacing, double hold) {
        std::vector<MidiEvent> e;
        double at = 0.0;
        for (const auto& chord : list) {
            for (int n : chord) { e.push_back({at, 0x90, n, 95}); e.push_back({at + hold, 0x80, n, 0}); }
            at += spacing;
        }
        return e;
    };
    play("B4_1_varsayilan_patch.wav", {}, chords({{48}, {60}, {72}, {60, 64, 67}, {57, 60, 64, 69}}, 0.8, 0.6), 4.5);
    play("B4_2_akorlar_uzun_release.wav", {{P::osc_a_unison, 14}, {P::filter_cutoff, 4500}, {P::env1_attack, 30}, {P::env1_release, 3000}},
         chords({{48, 60, 64, 67, 71}, {45, 57, 60, 64, 69}, {41, 53, 57, 60, 65}, {43, 55, 59, 62, 67}}, 1.5, 1.4), 9.0);
    std::vector<MidiEvent> fast;
    for (int i = 0; i < 64; ++i) {
        const int n = 48 + (i * 7) % 24;
        fast.push_back({i * 0.09, 0x90, n, 50 + (i * 37) % 77});
        fast.push_back({i * 0.09 + 0.05, 0x80, n, 0});
    }
    play("B4_3_hizli_notalar_velocity.wav", {{P::osc_a_position, 66}, {P::env1_release, 1500}, {P::velocity_amount, 80}}, fast, 8.0);
    std::vector<MidiEvent> expressive{{0.0, 0x90, 57, 100}, {4.5, 0x80, 57, 0}};
    for (int i = 0; i <= 100; ++i) {
        const int up = (int) (8192 + 8191 * std::sin(3.14159 * i / 100.0));
        expressive.push_back({0.8 + i * 0.01, 0xE0, up & 127, up >> 7});
        expressive.push_back({2.2 + i * 0.015, 0xB0, 1, i * 127 / 100});
    }
    play("B4_4_pitch_bend_mod_wheel.wav", {{P::env1_sustain, 90}, {P::filter_cutoff, 3000}}, expressive, 5.2);
}

void renderB5(const std::filesystem::path& folder) {
    using P = ParamId;
    const auto play = [&](const char* name, const Patch& patch, const std::vector<MidiEvent>& events, double seconds) {
        EngineRig rig;
        for (const auto& [id, value] : patch) rig.set(id, value);
        const auto x = rig.play(events, seconds);
        Take t;
        t.add({x.left, x.right}, 0.0, 1.0f, 0.0, 0.0);
        t.write(folder / name);
    };
    const auto notes = [](std::initializer_list<int> list, double spacing, double hold) {
        std::vector<MidiEvent> e;
        double at = 0.0;
        for (int n : list) { e.push_back({at, 0x90, n, 100}); e.push_back({at + hold, 0x80, n, 0}); at += spacing; }
        return e;
    };
    const Patch pluck{{P::env1_decay, 400}, {P::env1_sustain, 0}, {P::filter_cutoff, 700}, {P::env2_target, (float) ModTarget::cutoff}, {P::env2_amount, 55}, {P::env2_decay, 250}};
    const auto with = [](Patch base, Patch extra) { std::vector<std::pair<ParamId, float>> all(base); all.insert(all.end(), extra); return all; };
    const auto playAll = [&](const char* name, const std::vector<std::pair<ParamId, float>>& patch, const std::vector<MidiEvent>& e, double seconds) {
        EngineRig rig;
        for (const auto& [id, value] : patch) rig.set(id, value);
        const auto x = rig.play(e, seconds);
        Take t;
        t.add({x.left, x.right}, 0.0, 1.0f, 0.0, 0.0);
        t.write(folder / name);
    };
    playAll("B5_1_delay_375ms.wav", with(pluck, {{P::delay_mix, 35}, {P::delay_feedback, 50}}), notes({57, 64, 69, 72}, 0.75, 0.2), 6.0);
    playAll("B5_2_reverb_kisa_1s.wav", with(pluck, {{P::reverb_mix, 45}, {P::reverb_decay, 1}}), notes({57, 64, 69, 72}, 0.6, 0.2), 4.5);
    playAll("B5_3_reverb_uzun_8s.wav", with(pluck, {{P::reverb_mix, 50}, {P::reverb_decay, 8}, {P::reverb_tone, 9000}}), notes({57, 64, 69, 72}, 0.6, 0.2), 10.0);
    std::vector<MidiEvent> loud;
    for (int n : {36, 48, 55, 60, 64, 67, 71, 74}) { loud.push_back({0.0, 0x90, n, 127}); }
    for (int n : {36, 48, 55, 60, 64, 67, 71, 74}) { loud.push_back({2.5, 0x80, n, 0}); }
    play("B5_4_limiter_dolu_akor.wav", {{P::osc_a_level, 0}, {P::osc_b_level, 0}, {P::osc_a_unison, 20}, {P::filter_drive, 9}, {P::master_volume, 6}}, loud, 3.2);
}

// One file per category; its presets play one after another in the order of factory.json.
void renderPresets(const std::filesystem::path& folder) {
    std::map<std::string, Take> takes;
    std::map<std::string, double> at;
    for (const auto& p : kFactoryPresets) {
        EngineRig rig;
        for (int i = 0; i < p.numValues; ++i) rig.set(p.values[i].id, p.values[i].value);
        const std::string c = p.category;
        std::vector<MidiEvent> e;
        const auto note = [&](double t, int n, double hold) { e.push_back({t, 0x90, n, 100}); e.push_back({t + hold, 0x80, n, 0}); };
        const int n = p.note;
        double seconds = 5.0;
        if (c == "Pad" || c == "Effect") { for (int k : c == "Pad" ? std::vector<int>{0, 7, 12, 16} : std::vector<int>{0}) note(0, n + k, 4.0); seconds = 7.0; }
        else if (c == "Bass") for (int i = 0; i < 8; ++i) note(0.3 * i, n + std::array{0, 0, 12, 0, 3, 0, 7, 10}[(size_t) i], 0.24);
        else if (c == "Lead") for (int i = 0; i < 6; ++i) note(0.4 * i, n + std::array{0, 3, 7, 10, 12, 7}[(size_t) i], 0.38);
        else { for (int i = 0; i < 6; ++i) note(0.25 * i, n + std::array{0, 4, 7, 12, 7, 4}[(size_t) i], 0.2); for (int k : {0, 4, 7, 12}) note(1.8, n + k, 1.0); }
        std::stable_sort(e.begin(), e.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
        const auto x = rig.play(e, seconds);
        takes[c].add({x.left, x.right}, at[c], 1.0f, 0.0, 0.05);
        at[c] += seconds + 0.3;
    }
    for (auto& [name, take] : takes) take.write(folder / ("C_" + name + ".wav"));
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

    using P = ParamId;
    const auto whole = [](const char* name, const Patch& patch) {
        EngineRig rig;
        for (const auto& [id, value] : patch) rig.set(id, value);
        for (int i = 0; i < 16; ++i) rig.engine->midi(0x90, (std::uint8_t) (36 + 3 * i), 100);
        float l[128], r[128];
        double total = 0, worst = 0;
        const int blocks = (int) (2.0 * kRate / 128);
        for (int i = 0; i < blocks; ++i) {
            const auto start = std::chrono::steady_clock::now();
            rig.engine->render(l, r, 128);
            const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            total += t;
            if (i > 4) worst = std::max(worst, t);
        }
        std::printf("%-52s %%%.1f   en agir 128'lik blok %%%.0f\n", name, 100 * total * kRate / (128.0 * blocks), 100 * worst * kRate / 128);
    };
    std::printf("Butun motor, 16 nota:\n");
    whole("varsayilan patch", {{P::env1_sustain, 100}});
    whole("iki osilator, unison, filtre, delay, reverb", {{P::env1_sustain, 100}, {P::osc_b_level, -6}, {P::osc_a_unison, 20}, {P::osc_b_unison, 20}, {P::filter_cutoff, 2000}, {P::filter_drive, 6}, {P::delay_mix, 30}, {P::reverb_mix, 30}});
    whole("en agir: hareketli FM + fold, noise, efektler", {{P::env1_sustain, 100}, {P::osc_b_level, -6}, {P::osc_a_unison, 20}, {P::osc_b_unison, 20}, {P::osc_a_warp_type, (float) WarpA::fm}, {P::osc_a_warp_amt, 50}, {P::osc_b_warp_type, (float) WarpB::fold}, {P::osc_b_warp_amt, 50},
          {P::lfo1_target, (float) ModTarget::oscAWarp}, {P::lfo1_amount, 50}, {P::lfo2_target, (float) ModTarget::oscBPosition}, {P::lfo2_amount, 50}, {P::noise_level, -20}, {P::filter_cutoff, 2000}, {P::filter_drive, 6}, {P::delay_mix, 30}, {P::reverb_mix, 30}});
}

// One file per character: eight presses of the Randomise button.
void renderCharacters(const std::filesystem::path& folder) {
    Randomiser randomiser;
    for (int c = 0; c < kNumCharacters; ++c) {
        Rng rng(2026);
        Take take;
        const bool bass = c == (int) Character::bass, lead = c == (int) Character::lead;
        const double seconds = bass ? 2.4 : lead ? 3.5 : 5.0;
        for (int i = 0; i < 8; ++i) {
            EngineRig rig;
            const auto p = randomiser.make((Character) c, rng).value();
            for (size_t k = 0; k < p.size(); ++k) rig.set((ParamId) k, p[k]);
            std::vector<MidiEvent> e;
            const int n = kCharacters[c].note;
            const auto note = [&](double t, int key, double hold) { e.push_back({t, 0x90, key, 100}); e.push_back({t + hold, 0x80, key, 0}); };
            if (bass) for (int k = 0; k < 6; ++k) note(0.3 * k, n + std::array{0, 0, 12, 0, 3, 7}[(size_t) k], 0.24);
            else if (lead) for (int k = 0; k < 6; ++k) note(0.4 * k, n + std::array{0, 3, 7, 10, 12, 7}[(size_t) k], 0.38);
            else if (c == (int) Character::pad) for (int k : {0, 3, 7, 12}) note(0, n + k, 3.0);
            else note(0, n, 3.0);
            std::stable_sort(e.begin(), e.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
            const auto x = rig.play(e, seconds);
            take.add({x.left, x.right}, i * (seconds + 0.2), 1.0f, 0.0, 0.3);
        }
        take.write(folder / (std::string("Random_") + kCharacters[c].name + ".wav"));
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("kullanim: %s <klasor> | --bench\n", argv[0]); return 1; }
    if (std::strcmp(argv[1], "--bench") == 0) { bench(); return 0; }
    const std::filesystem::path root = argv[1];
    for (const char* stage : {"B1", "B2", "B3", "B4", "B5", "C", "Random"}) std::filesystem::create_directories(root / stage);
    renderB1(root / "B1");
    renderB2(root / "B2");
    renderB3(root / "B3");
    renderB4(root / "B4");
    renderB5(root / "B5");
    renderPresets(root / "C");
    renderCharacters(root / "Random");
    return 0;
}
