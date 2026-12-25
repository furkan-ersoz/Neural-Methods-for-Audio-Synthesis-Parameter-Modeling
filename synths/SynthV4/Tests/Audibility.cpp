// Measures, over all factory presets, how much each knob changes the sound and whether two knobs do the same thing.
// Prints a Markdown report.
#include "EngineRig.h"
#include "ParamCodec.h"
#include "Perception.h"
#include "Presets.gen.h"
#include <atomic>
#include <cstdio>
#include <map>
#include <thread>

using namespace ssv4;
using namespace analysis;

namespace {

// Presets that end quickly or keep a module off cannot show every knob, so two plain sounds are added to the thirty.
constexpr PresetValue kLongRelease[] = {{ParamId::env1_sustain, 100}, {ParamId::env1_release, 4000}, {ParamId::filter_type, (float) FilterType::lp24}, {ParamId::filter_cutoff, 300}, {ParamId::env2_sustain, 100}, {ParamId::env2_target, (float) ModTarget::cutoff}, {ParamId::env2_amount, 60}};
constexpr PresetValue kOnlyB[] = {{ParamId::osc_a_level, -60}, {ParamId::osc_b_level, -6}, {ParamId::osc_b_warp_type, (float) WarpB::fold}, {ParamId::osc_b_warp_amt, 40}, {ParamId::env1_sustain, 100}};

std::vector<FactoryPreset> allSounds() {
    std::vector<FactoryPreset> all(std::begin(kFactoryPresets), std::end(kFactoryPresets));
    all.push_back({"(uzun release)", "", 57, kLongRelease, (int) std::size(kLongRelease)});
    all.push_back({"(yalniz osc B)", "", 57, kOnlyB, (int) std::size(kOnlyB)});
    return all;
}
const std::vector<FactoryPreset> kSounds = allSounds();
const int kNumSounds = (int) kSounds.size();

MelImage render(const FactoryPreset& preset, ParamId changed, float value) {
    EngineRig rig;
    for (int i = 0; i < preset.numValues; ++i) rig.set(preset.values[i].id, preset.values[i].value);
    rig.set(changed, value);
    auto x = rig.play({{0, 0x90, preset.note, 100}, {0.6, 0x80, preset.note, 0}}, 1.2);
    for (size_t i = 0; i < x.left.size(); ++i) x.left[i] = 0.5f * (x.left[i] + x.right[i]);
    return melImage(x.left, 44100);
}

float presetValue(const FactoryPreset& preset, ParamId id) {
    float v = info(id).def;
    for (int i = 0; i < preset.numValues; ++i) if (preset.values[i].id == id) v = preset.values[i].value;
    return v;
}

struct Result { std::vector<double> steps; std::vector<float> direction; double strength = 0; };

} // namespace

int main() {
    std::vector<std::vector<Result>> results((size_t) kNumPatchParams, std::vector<Result>((size_t) kNumSounds));
    std::atomic<int> next{0};
    const auto work = [&] {
        for (int job; (job = next++) < kNumPatchParams * kNumSounds;) {
            const auto& p = kParams[job / kNumSounds];
            const auto& preset = kSounds[(size_t) (job % kNumSounds)];
            auto& out = results[(size_t) (job / kNumSounds)][(size_t) (job % kNumSounds)];
            const int points = p.curve == Curve::choice ? p.numChoices : 5;
            MelImage last;
            for (int i = 0; i < points; ++i) {
                auto image = render(preset, p.param, ParamCodec::toValue(p.param, (float) i / (float) (points - 1)));
                if (i > 0) out.steps.push_back(audibleDistance(last, image));
                last = std::move(image);
            }
            if (p.curve == Curve::choice) continue;
            const float at = ParamCodec::toNorm(p.param, presetValue(preset, p.param)), step = at > 0.85f ? -0.1f : 0.1f;
            const auto a = render(preset, p.param, ParamCodec::toValue(p.param, at)), b = render(preset, p.param, ParamCodec::toValue(p.param, at + step));
            out.strength = audibleDistance(a, b);
            for (size_t t = 0; t < a.size(); ++t) for (size_t k = 0; k < kMelBands; ++k) out.direction.push_back((b[t][k] - a[t][k]) * (step > 0 ? 1.0f : -1.0f));
        }
    };
    std::vector<std::thread> threads;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency() - 1); ++i) threads.emplace_back(work);
    for (auto& t : threads) t.join();

    std::printf("## Knob basina degisim\n\nKnob'un ceyrek turu (secimlerde bir sonraki secenek) sesi kac dB degistiriyor. 30 hazir ses ve 2 olcum sesi.\n\n");
    std::printf("| Parametre | En duyulur oldugu ses | O seste ortalama | O seste en zayif adim | Duyuldugu ses sayisi |\n|---|---|---|---|---|\n");
    for (int i = 0; i < kNumPatchParams; ++i) {
        double best = -1, weakest = 0;
        int where = 0, heard = 0;
        for (int c = 0; c < kNumSounds; ++c) {
            const auto& s = results[(size_t) i][(size_t) c].steps;
            double sum = 0;
            for (double x : s) sum += x;
            sum /= (double) s.size();
            heard += *std::max_element(s.begin(), s.end()) > 1.0;
            if (sum > best) { best = sum; where = c; weakest = *std::min_element(s.begin(), s.end()); }
        }
        std::printf("| %s | %s | %.1f | %.1f | %d%s |\n", kParams[i].id, kSounds[(size_t) where].name, best, weakest, heard, best < 1.0 ? " **ZAYIF**" : "");
    }

    struct Pair { int a, b, n; double mean, low; };
    std::vector<Pair> pairs;
    for (int a = 0; a < kNumPatchParams; ++a)
        for (int b = a + 1; b < kNumPatchParams; ++b) {
            Pair pair{a, b, 0, 0, 1};
            for (int c = 0; c < kNumSounds; ++c) {
                const auto &x = results[(size_t) a][(size_t) c], &y = results[(size_t) b][(size_t) c];
                if (x.strength < 0.5 || y.strength < 0.5) continue;
                double xy = 0, xx = 0, yy = 0;
                for (size_t k = 0; k < x.direction.size(); ++k) { xy += x.direction[k] * y.direction[k]; xx += x.direction[k] * x.direction[k]; yy += y.direction[k] * y.direction[k]; }
                const double like = std::abs(xy) / std::sqrt(xx * yy + 1e-12);
                pair.mean += like;
                pair.low = std::min(pair.low, like);
                ++pair.n;
            }
            if (pair.n >= 3) { pair.mean /= pair.n; pairs.push_back(pair); }
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.mean > y.mean; });
    std::printf("\n## Birbirine en cok benzeyen ciftler\n\n1,00 = ses tam ayni yonde degisiyor. \"En dusuk\" 1'e yakinsa cift her seste ayni isi yapiyor demektir.\n\n| Cift | Ortalama | En dusuk | Ses sayisi |\n|---|---|---|---|\n");
    for (size_t i = 0; i < 15 && i < pairs.size(); ++i)
        std::printf("| %s / %s | %.2f | %.2f | %d |\n", kParams[pairs[i].a].id, kParams[pairs[i].b].id, pairs[i].mean, pairs[i].low, pairs[i].n);
}
