// The engine and the Random button for a web page. The page loads this module twice: in an AudioWorklet for the sound and
// in a Worker for drawing patches, which is too slow for an audio thread. No JUCE, no threads, no JavaScript glue.
#include "Characters.h"
#include "Presets.gen.h"
#include "SynthEngine.h"
#include <memory>
#define EXPORT(name) extern "C" __attribute__((export_name(#name))) auto name

using namespace ssv4;

namespace {
constexpr int kBlock = 128;
std::unique_ptr<SynthEngine> engine;
std::unique_ptr<Randomiser> randomiser;
float sound[2 * kBlock]; // left, then right
Patch patch;
char text[64];
} // namespace

EXPORT(start)(float sampleRate) -> void { engine = std::make_unique<SynthEngine>(); engine->prepare(sampleRate, kBlock); }
EXPORT(midi)(int status, int data1, int data2) -> void { engine->midi((std::uint8_t) status, (std::uint8_t) data1, (std::uint8_t) data2); }
EXPORT(set)(int id, float value) -> void { engine->setParam((ParamId) id, value); }
EXPORT(latency)() -> int { return engine->latencySamples(); }
EXPORT(render)(int n) -> const float* { engine->render(sound, sound + kBlock, n); return sound; }

EXPORT(draw)(int character, unsigned seed) -> const float* {
    if (!randomiser) randomiser = std::make_unique<Randomiser>();
    Rng rng(seed);
    const auto p = randomiser->make((Character) character, rng);
    if (!p) return nullptr;
    patch = *p;
    return patch.data();
}
EXPORT(preset)(int i) -> const float* {
    for (std::size_t k = 0; k < patch.size(); ++k) patch[k] = kParams[k].def;
    for (int k = 0; k < kFactoryPresets[i].numValues; ++k) patch[(std::size_t) kFactoryPresets[i].values[k].id] = kFactoryPresets[i].values[k].value;
    return patch.data();
}
EXPORT(presets)() -> int { return (int) std::size(kFactoryPresets); }
EXPORT(presetName)(int i) -> const char* { return kFactoryPresets[i].name; }
EXPORT(presetNote)(int i) -> int { return kFactoryPresets[i].note; }

EXPORT(params)() -> int { return kNumPatchParams; }
EXPORT(paramId)(int i) -> const char* { return kParams[i].id; }
EXPORT(toNorm)(int id, float value) -> float { return ParamCodec::toNorm((ParamId) id, value); }
EXPORT(toValue)(int id, float norm) -> float { return ParamCodec::toValue((ParamId) id, norm); }
EXPORT(toText)(int id, float value) -> const char* { ParamCodec::toText((ParamId) id, value, text, sizeof text); return text; }
