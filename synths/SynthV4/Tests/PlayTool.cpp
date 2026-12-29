// Plays patches and draws random ones, for listening examples and measurements:
//   SynthV4Play play JOBS              every job is three lines:
//       wav PATH SECONDS
//       patch id=value ...             real units, choices as their index; what is left out keeps its default
//       notes start:length:note:velocity ...
//   SynthV4Play draw CHARACTER FROM COUNT   one JSON object per seed, as the plugin's Random button makes them
//   SynthV4Play factory                     the factory presets as JSON
//   SynthV4Play embed CHARACTER|factory COUNT OUT NOTE   float32 mono sounds of 4 s each, note held 2 s
// Nothing is added to the engine's output. WAV files are stereo float32, so nothing is clipped or rescaled.
#include "Characters.h"
#include "EngineRig.h"
#include "Presets.gen.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace ssv4;

namespace {

constexpr double kRate = 44100;

Patch defaults() {
    Patch p{};
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = kParams[i].def;
    return p;
}

std::size_t index(const std::string& id) {
    for (std::size_t i = 0; i < (std::size_t) kNumPatchParams; ++i) if (id == kParams[i].id) return i;
    throw std::runtime_error("no such parameter: " + id);
}

Character character(const std::string& id) {
    for (int i = 0; i < kNumCharacters; ++i) if (id == kCharacters[i].id) return (Character) i;
    throw std::runtime_error("no such character: " + id);
}

EngineRig::Output play(const Patch& patch, const std::vector<MidiEvent>& events, double seconds) {
    EngineRig rig(kRate);
    for (std::size_t i = 0; i < patch.size(); ++i) rig.set((ParamId) i, patch[i]);
    return rig.play(events, seconds, 128);
}

void writeWav(const std::string& path, const EngineRig::Output& x) {
    std::ofstream f(path, std::ios::binary);
    const auto n = (std::uint32_t) x.left.size(), bytes = n * 8;
    const auto u32 = [&](std::uint32_t v) { f.write((const char*) &v, 4); };
    const auto u16 = [&](std::uint16_t v) { f.write((const char*) &v, 2); };
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8);
    u32(16); u16(3); u16(2); u32((std::uint32_t) kRate); u32((std::uint32_t) kRate * 8); u16(8); u16(32);
    f.write("data", 4); u32(bytes);
    for (std::size_t i = 0; i < n; ++i) for (float v : {(float) x.left[i], (float) x.right[i]}) f.write((const char*) &v, 4);
    if (!f) throw std::runtime_error("cannot write " + path);
}

void printPatch(const Patch& p) {
    std::printf("{");
    for (std::size_t i = 0; i < p.size(); ++i) std::printf("%s\"%s\": %.9g", i ? ", " : "", kParams[i].id, (double) p[i]);
    std::printf("}");
}

std::vector<Patch> factory() {
    std::vector<Patch> all;
    for (const auto& preset : kFactoryPresets) {
        auto p = defaults();
        for (int i = 0; i < preset.numValues; ++i) p[(std::size_t) preset.values[i].id] = preset.values[i].value;
        all.push_back(p);
    }
    return all;
}

void playJobs(const char* path) {
    std::ifstream in(path);
    std::string line;
    const auto next = [&](const char* word) {
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            if (line.rfind(word, 0) != 0) throw std::runtime_error("expected '" + std::string(word) + "': " + line);
            line.erase(0, std::strlen(word));
            return true;
        }
        return false;
    };
    while (next("wav ")) {
        const auto cut = line.rfind(' ');
        const std::string out = line.substr(0, cut);
        const double seconds = std::stod(line.substr(cut + 1));
        auto patch = defaults();
        if (!next("patch")) throw std::runtime_error("no patch");
        std::istringstream words(line);
        for (std::string w; words >> w;) {
            const auto eq = w.find('=');
            const auto i = index(w.substr(0, eq));
            patch[i] = ParamCodec::clamp((ParamId) i, std::stof(w.substr(eq + 1)));
        }
        if (!next("notes")) throw std::runtime_error("no notes");
        std::vector<MidiEvent> events;
        std::istringstream notes(line);
        for (std::string w; notes >> w;) {
            double at = 0, length = 0;
            int note = 0, velocity = 0;
            if (std::sscanf(w.c_str(), "%lf:%lf:%d:%d", &at, &length, &note, &velocity) != 4) throw std::runtime_error("bad note: " + w);
            events.push_back({at, 0x90, note, velocity});
            events.push_back({at + length, 0x80, note, 0});
        }
        std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
        writeWav(out, play(patch, events, seconds));
    }
}

} // namespace

int main(int argc, char** argv) try {
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "play" && argc == 3) playJobs(argv[2]);
    else if (what == "draw" && argc == 5) {
        const auto c = character(argv[2]);
        Randomiser randomiser;
        for (std::uint64_t seed = std::stoull(argv[3]), end = seed + std::stoull(argv[4]); seed < end; ++seed) {
            Rng rng(seed);
            const auto patch = randomiser.make(c, rng);
            std::printf("{\"seed\": %llu, \"patch\": ", (unsigned long long) seed);
            if (patch) printPatch(*patch); else std::printf("null");
            std::printf("}\n");
        }
    } else if (what == "factory") {
        std::size_t i = 0;
        for (const auto& p : factory()) {
            std::printf("{\"name\": \"%s\", \"category\": \"%s\", \"patch\": ", kFactoryPresets[i].name, kFactoryPresets[i].category);
            printPatch(p);
            std::printf("}\n");
            ++i;
        }
    } else if (what == "embed" && argc == 6) {
        std::vector<Patch> patches;
        if (std::string(argv[2]) == "factory") patches = factory();
        else {
            Randomiser randomiser;
            for (int seed = 1; seed <= std::stoi(argv[3]); ++seed) {
                Rng rng((std::uint64_t) seed);
                if (const auto p = randomiser.make(character(argv[2]), rng)) patches.push_back(*p);
            }
        }
        std::ofstream f(argv[4], std::ios::binary);
        const int note = std::stoi(argv[5]);
        for (const auto& p : patches) {
            const auto x = play(p, {{0, 0x90, note, 100}, {2, 0x80, note, 0}}, 4);
            for (std::size_t i = 0; i < x.left.size(); ++i) {
                const auto v = (float) (0.5 * ((double) x.left[i] + (double) x.right[i]));
                f.write((const char*) &v, 4);
            }
        }
        std::printf("%zu\n", patches.size());
    } else throw std::runtime_error("usage: play JOBS | draw CHARACTER FROM COUNT | factory | embed CHARACTER|factory COUNT OUT NOTE");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
