#pragma once
#include "Characters.h"
#include <atomic>
#include <functional>
#include <juce_core/juce_core.h>
#include <memory>
#include <optional>

namespace ssv4 {

// The trained flow model, as ml/export.py writes it: a folder with model.json and ONNX files. The parameter order, the
// step times, the guidance and the sound's format come from model.json. search() is export.py's search() followed by the
// choice evaluate.py makes: every candidate is played by the real engine and the one nearest to the target wins.
class PatchModel {
public:
    static constexpr int kCandidates = 16;

    struct Spec {
        juce::File encoder, step, decode, distance;
        std::vector<ParamId> order; // of the values the model gives
        std::vector<float> times;
        float guidance = 1;
        int stateSize = 0, samples = 0, lowestNote = 0, highestNote = 0, unknownNote = 0;
        double sampleRate = 0, peakDb = 0;

        int steps() const { return (int) times.size() - 1; }
        int playable(int note) const; // moved by octaves into the range the model knows; -1: the note for "unknown"
        int noiseSize() const { return kCandidates * stateSize; }
    };
    static juce::File bundledFolder();
    static juce::String read(const juce::File& folder, Spec&); // the reason why it cannot be used, or nothing

    // Shared by all plugins in the process as long as one of them holds it. Slow the first time; throws.
    static std::shared_ptr<PatchModel> open(const Spec&);
    ~PatchModel();

    enum class Stage { listening, deciding, playing };
    struct Candidate { Patch patch{}; float seconds = 0, db = 0; };
    struct Found {
        std::vector<Candidate> candidates;
        size_t best = 0;
        std::array<float, kNumPatchParams> agreement{}; // share of the candidates that agree with the best one
        struct { double encoder = 0, steps = 0, play = 0, distance = 0; } took; // seconds
    };
    using Progress = std::function<void(Stage, int step)>;

    // `sound` comes from prepareTarget(), `noise` holds noiseSize() normal numbers. Nothing if `stop` was set. Throws.
    std::optional<Found> search(const std::vector<float>& sound, int note, const std::vector<float>& noise, std::uint32_t noteSeed, const Progress&, const std::atomic<bool>& stop);
    static std::vector<float> noise(const Spec&, std::uint64_t seed);
    static constexpr std::uint32_t kNoteSeed = 1; // the target's own noise sequence cannot be known

private:
    struct Sessions;
    explicit PatchModel(const Spec&);
    const Spec spec_;
    std::unique_ptr<Sessions> sessions_;
};

} // namespace ssv4
