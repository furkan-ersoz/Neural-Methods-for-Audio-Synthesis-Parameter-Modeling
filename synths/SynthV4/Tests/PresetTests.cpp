#include "EngineRig.h"
#include "ParamCodec.h"
#include "Perception.h"
#include "Presets.gen.h"
#include "TestFramework.h"
#include <cstdlib>
#include <cstring>
#include <fstream>

using namespace ssv4;
using namespace analysis;

namespace {

void load(EngineRig& rig, const FactoryPreset& preset) {
    for (int i = 0; i < preset.numValues; ++i) rig.set(preset.values[i].id, preset.values[i].value);
}

EngineRig::Output playPreset(const FactoryPreset& preset, std::vector<int> notes, double hold, double total, int velocity = 100) {
    EngineRig rig;
    load(rig, preset);
    std::vector<MidiEvent> e;
    for (int n : notes) e.push_back({0, 0x90, n, velocity});
    for (int n : notes) e.push_back({hold, 0x80, n, 0});
    return rig.play(e, total);
}

} // namespace

TEST(Presets, coverEveryCategory) {
    CHECK_EQ(kNumFactoryPresets, 30);
    for (const char* category : {"Bass", "Lead", "Pad", "Pluck", "Key", "Bell", "Effect"}) {
        int n = 0;
        for (const auto& p : kFactoryPresets) n += std::strcmp(p.category, category) == 0;
        CHECK_MSG(n >= 3, category);
    }
}

TEST(Presets, useEveryModuleAndTable) {
    std::array<bool, kNumParams> used{};
    std::array<bool, 8> tables{};
    for (const auto& p : kFactoryPresets)
        for (int i = 0; i < p.numValues; ++i) {
            const auto& v = p.values[i];
            if (v.value != info(v.id).def) used[(size_t) v.id] = true;
            if (v.id == ParamId::osc_a_table || v.id == ParamId::osc_b_table) tables[(size_t) v.value] = true;
        }
    for (int i = 0; i < kNumPatchParams; ++i) CHECK_MSG(used[(size_t) i], kParams[i].id);
    for (bool t : tables) CHECK(t);
}

TEST(Presets, areEquallyLoudAndNeverLimited) {
    for (const auto& p : kFactoryPresets) {
        const auto x = playPreset(p, {p.note}, 3.0, 4.0);
        const double loud = loudest(x.left, x.right, 44100);
        if (std::getenv("SSV4_PRINT")) std::printf("  %-16s %6.1f LUFS  tepe %5.1f\n", p.name, loud, db(std::max(peak(x.left), peak(x.right))));
        CHECK_MSG(loud > -23.5 && loud < -16.5, std::string(p.name) + " " + std::to_string(loud));
        const bool mono = std::strcmp(p.category, "Bass") == 0;
        const auto chord = playPreset(p, mono ? std::vector<int>{p.note} : std::vector<int>{p.note, p.note + 4, p.note + 7, p.note + 12}, 1.0, 1.5);
        CHECK_MSG(std::max(peak(chord.left), peak(chord.right)) < 0.95, std::string(p.name) + " akor " + std::to_string(peak(chord.left)));
    }
}

TEST(Presets, endInSilence) {
    for (const auto& p : kFactoryPresets) {
        EngineRig rig;
        load(rig, p);
        const double tail = rig.engine->tailSeconds() + 2.0 * rig.engine->param(ParamId::env1_release) / 1000.0;
        const double total = 0.3 + std::min(tail, 25.0) + 0.5;
        const auto x = rig.play({{0, 0x90, p.note, 100}, {0.3, 0x80, p.note, 0}}, total).left;
        CHECK_MSG(db(rms(x, x.size() - 11025)) < -55, std::string(p.name) + " " + std::to_string(db(rms(x, x.size() - 11025))));
        CHECK_EQ(rig.engine->soundingVoices(), 0);
    }
}

// Freezes the sound: any engine change that alters a factory preset must be a decision, not an accident.
// Rewrite the reference with SSV4_WRITE_REFERENCE=1.
TEST(Presets, matchTheFrozenSound) {
    const bool write = std::getenv("SSV4_WRITE_REFERENCE") != nullptr;
    std::fstream file(SSV4_REFERENCE, write ? std::ios::out : std::ios::in);
    CHECK(file.good());
    for (const auto& p : kFactoryPresets) {
        const auto image = melImage(playPreset(p, {p.note}, 0.8, 1.4).left, 44100);
        std::string name = p.name;
        std::replace(name.begin(), name.end(), ' ', '_');
        if (write) file << name;
        else {
            std::string stored;
            file >> stored;
            CHECK_EQ(stored, name);
        }
        double worst = 0;
        for (size_t part = 0; part < 4; ++part)
            for (size_t band = 0; band < kMelBands; band += 4) {
                double sum = 0;
                const size_t from = image.size() * part / 4, to = image.size() * (part + 1) / 4;
                for (size_t t = from; t < to; ++t) for (size_t b = band; b < band + 4; ++b) sum += image[t][b];
                const double value = sum / (double) ((to - from) * 4);
                if (write) { file << ' ' << std::round(value * 100) / 100; continue; }
                double stored = 1e9;
                file >> stored;
                worst = std::max(worst, std::abs(value - stored));
            }
        if (write) file << '\n';
        CHECK_MSG(worst < 0.1, std::string(p.name) + " " + std::to_string(worst));
    }
}

TEST(Presets, soundDifferentFromEachOther) {
    std::vector<MelImage> images;
    for (const auto& p : kFactoryPresets) images.push_back(melImage(playPreset(p, {57}, 1.0, 1.5).left, 44100));
    for (size_t i = 0; i < images.size(); ++i)
        for (size_t j = i + 1; j < images.size(); ++j)
            CHECK_MSG(audibleDistance(images[i], images[j]) > 4.0, std::string(kFactoryPresets[i].name) + " / " + kFactoryPresets[j].name + " " + std::to_string(audibleDistance(images[i], images[j])));
}
