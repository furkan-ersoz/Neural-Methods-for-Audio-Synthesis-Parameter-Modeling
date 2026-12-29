#include "PatchModel.h"
#include "Clip.h"
#include "OnnxRuntime.h"
#include "ParamCodec.h"
#include <chrono>
#include <cmath>
#include <mutex>
#include <random>
#include <thread>

namespace ssv4 {

namespace {

int halfTheCores() { return std::max(1, juce::SystemStats::getNumPhysicalCpus() / 2); } // the rest is for the host's audio

Ort::Session load(const Ort::Env& env, const juce::File& file, int threads) {
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(threads);
    options.SetInterOpNumThreads(1);
    options.AddConfigEntry("session.intra_op.allow_spinning", "0"); // waiting threads must not burn a core
    options.DisableCpuMemArena();                                    // memory goes back after a search
#if JUCE_WINDOWS
    return Ort::Session(env, file.getFullPathName().toWideCharPointer(), options);
#else
    return Ort::Session(env, file.getFullPathName().toRawUTF8(), options);
#endif
}

Ort::Value tensor(const float* data, std::vector<std::int64_t> shape) {
    size_t n = 1;
    for (auto d : shape) n *= (size_t) d;
    static const auto memory = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeDefault);
    return Ort::Value::CreateTensor<float>(memory, const_cast<float*>(data), n, shape.data(), shape.size());
}

template <size_t In, size_t Out>
std::vector<Ort::Value> run(Ort::Session& session, const char* const (&in)[In], const Ort::Value* values, const char* const (&out)[Out]) {
    return session.Run(Ort::RunOptions{nullptr}, in, values, In, out, Out);
}

void expectSize(const Ort::Value& v, size_t n) {
    if (v.GetTensorTypeAndShapeInfo().GetElementCount() != n) throw std::runtime_error("the model's output has another size");
}

class Stopwatch {
public:
    double lap() {
        const auto now = std::chrono::steady_clock::now();
        return std::chrono::duration<double>(now - std::exchange(last_, now)).count();
    }
private:
    std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
};

} // namespace

struct PatchModel::Sessions {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "SynthV4"};
    Ort::Session encoder, step, decode, distance;
    explicit Sessions(const Spec& s)
        : encoder(load(env, s.encoder, halfTheCores())), step(load(env, s.step, halfTheCores())), decode(load(env, s.decode, 1)), distance(load(env, s.distance, halfTheCores())) {}
};

int PatchModel::Spec::playable(int note) const {
    if (note < 0) return unknownNote;
    while (note < lowestNote) note += 12;
    while (note > highestNote) note -= 12;
    return note;
}

juce::File PatchModel::bundledFolder() {
    const auto folder = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto bundled = folder.getSiblingFile("Resources").getChildFile("model"); // macOS bundles and every VST3
    return bundled.isDirectory() ? bundled : folder.getChildFile("Resources").getChildFile("model");
}

juce::String PatchModel::read(const juce::File& folder, Spec& spec) {
    const auto file = folder.getChildFile("model.json");
    if (!file.existsAsFile()) return "Model not found";
    const auto json = juce::JSON::parse(file);
    if (!json.isObject()) return "model.json is damaged";
    if (json["synth"].toString() != "SynthV4" || json["model"].toString() != "flow") return "Not a SynthV4 flow model";
    if (json["schema_digest"].toString() != kSchemaDigest) return "Model is for another parameter schema";

    spec = {};
    if (const auto* ids = json["params"].getArray())
        for (const auto& id : *ids)
            for (int i = 0; i < kNumPatchParams; ++i) if (id.toString() == kParams[i].id) spec.order.push_back((ParamId) i);
    auto sorted = spec.order;
    std::sort(sorted.begin(), sorted.end());
    if (sorted.size() != (size_t) kNumPatchParams || std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) return "Model has other parameters";

    if (const auto* times = json["times"].getArray()) for (const auto& t : *times) spec.times.push_back((float) (double) t);
    if (const auto* state = json["state"].getArray()) for (const auto& s : *state) spec.stateSize += (int) s["size"];
    spec.guidance = (float) (double) json["guidance"];
    const auto audio = json["audio"], note = json["note"];
    spec.sampleRate = audio["sample_rate"];
    spec.samples = audio["samples"];
    spec.peakDb = audio["peak_dbfs"];
    spec.lowestNote = note["range"][0];
    spec.highestNote = note["range"][1];
    spec.unknownNote = note["unknown"];
    if (spec.steps() < 1 || spec.stateSize < 1 || !json.hasProperty("guidance") || spec.lowestNote < 0 || spec.highestNote > 127 || spec.highestNote - spec.lowestNote < 11
        || spec.unknownNote < spec.lowestNote || spec.unknownNote > spec.highestNote) return "model.json is damaged";
    // Candidates are played by the code that made the training clips, so its format is the only one that can be compared.
    if ((int) audio["channels"] != 1 || !juce::exactlyEqual(spec.sampleRate, (double) datagen::kSampleRate) || spec.samples != datagen::kClipSamples || !juce::exactlyEqual(spec.peakDb, datagen::kPeakDb))
        return "Model needs another sound format";
    for (const auto& [name, target] : {std::pair{"encoder", &spec.encoder}, {"flow_step", &spec.step}, {"decode", &spec.decode}, {"distance", &spec.distance}}) {
        const auto path = json["files"][name]["file"].toString();
        *target = folder.getChildFile(path);
        if (path.isEmpty() || !target->existsAsFile()) return juce::String("Model file missing: ") + name + ".onnx";
    }
    return {};
}

std::shared_ptr<PatchModel> PatchModel::open(const Spec& spec) {
    static std::mutex lock;
    static std::weak_ptr<PatchModel> last;
    const std::lock_guard<std::mutex> hold(lock);
    if (auto model = last.lock(); model != nullptr && model->spec_.encoder == spec.encoder) return model;
    std::shared_ptr<PatchModel> model(new PatchModel(spec));
    last = model;
    return model;
}

PatchModel::PatchModel(const Spec& spec) : spec_(spec) {
    openOnnxRuntime();
    sessions_ = std::make_unique<Sessions>(spec);
}
PatchModel::~PatchModel() = default;

std::vector<float> PatchModel::noise(const Spec& spec, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::normal_distribution<float> normal;
    std::vector<float> x((size_t) spec.noiseSize());
    for (auto& v : x) v = normal(rng);
    return x;
}

std::optional<PatchModel::Found> PatchModel::search(const std::vector<float>& sound, int note, const std::vector<float>& noise, std::uint32_t noteSeed, const Progress& progress, const std::atomic<bool>& stop) {
    if (sound.size() != (size_t) spec_.samples || noise.size() != (size_t) spec_.noiseSize()) throw std::runtime_error("wrong size");
    Found found;
    Stopwatch watch;
    const std::int64_t n = kCandidates, size = spec_.stateSize, samples = spec_.samples;

    progress(Stage::listening, 0);
    std::int64_t given = note;
    const std::int64_t one = 1;
    Ort::Value heard[] = {tensor(sound.data(), {1, 1, samples}), Ort::Value::CreateTensor<std::int64_t>(Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeDefault), &given, 1, &one, 1)};
    auto summaries = run(sessions_->encoder, {"audio", "note"}, heard, {"summary", "nothing"});
    found.took.encoder = watch.lap();

    auto x = noise;
    float now = 0;
    Ort::Value with[] = {tensor(x.data(), {n, size}), tensor(&now, {1}), std::move(summaries[0])}, without[] = {tensor(x.data(), {n, size}), tensor(&now, {1}), std::move(summaries[1])};
    for (int k = 0; k < spec_.steps(); ++k) {
        if (stop) return {};
        progress(Stage::deciding, k + 1);
        now = spec_.times[(size_t) k];
        const auto a = run(sessions_->step, {"state", "time", "summary"}, with, {"velocity"});
        if (stop) return {};
        const auto b = run(sessions_->step, {"state", "time", "summary"}, without, {"velocity"});
        expectSize(a[0], x.size());
        expectSize(b[0], x.size());
        const float *va = a[0].GetTensorData<float>(), *vb = b[0].GetTensorData<float>();
        const float dt = spec_.times[(size_t) k + 1] - now;
        for (size_t i = 0; i < x.size(); ++i) x[i] += dt * (vb[i] + spec_.guidance * (va[i] - vb[i]));
    }
    const auto state = tensor(x.data(), {n, size});
    const auto decoded = run(sessions_->decode, {"state"}, &state, {"values", "seconds"});
    expectSize(decoded[0], (size_t) n * spec_.order.size());
    expectSize(decoded[1], (size_t) n);
    found.candidates.resize((size_t) n);
    for (size_t c = 0; c < found.candidates.size(); ++c) {
        auto& candidate = found.candidates[c];
        const float* values = decoded[0].GetTensorData<float>() + c * spec_.order.size();
        for (size_t i = 0; i < spec_.order.size(); ++i) candidate.patch[(size_t) spec_.order[i]] = ParamCodec::clamp(spec_.order[i], values[i]);
        candidate.seconds = juce::jlimit(0.0f, (float) samples / datagen::kSampleRate, decoded[1].GetTensorData<float>()[c]);
    }
    found.took.steps = watch.lap();

    if (stop) return {};
    progress(Stage::playing, 0);
    std::vector<float> sounds((size_t) (n * samples));
    std::vector<char> played((size_t) n);
    std::atomic<size_t> next{0};
    const auto play = [&] {
        try {
            datagen::ClipMaker maker;
            for (size_t c; !stop && (c = next++) < found.candidates.size();) {
                const auto made = maker.render({found.candidates[c].patch, note, found.candidates[c].seconds}, noteSeed, 1);
                std::transform(made.audio.begin(), made.audio.end(), sounds.begin() + (std::ptrdiff_t) c * samples, [](std::int16_t v) { return (float) v / 32768.0f; });
                played[c] = 1;
            }
        } catch (const std::exception&) {} // that candidate counts as not played
    };
    std::vector<std::thread> threads;
    for (int t = 0; t < std::min(halfTheCores(), (int) n); ++t) threads.emplace_back(play);
    for (auto& t : threads) t.join();
    found.took.play = watch.lap();
    if (stop) return {};

    const Ort::Value pair[] = {tensor(sounds.data(), {n, 1, samples}), tensor(sound.data(), {1, 1, samples})};
    const auto db = run(sessions_->distance, {"sounds", "target"}, pair, {"db"});
    expectSize(db[0], (size_t) n);
    for (size_t c = 0; c < found.candidates.size(); ++c) {
        const float d = db[0].GetTensorData<float>()[c];
        found.candidates[c].db = played[c] && std::isfinite(d) ? d : INFINITY;
        if (found.candidates[c].db < found.candidates[found.best].db) found.best = c;
    }
    if (!std::isfinite(found.candidates[found.best].db)) throw std::runtime_error("no candidate could be played");
    found.took.distance = watch.lap();

    const auto& best = found.candidates[found.best].patch;
    for (size_t i = 0; i < best.size(); ++i) {
        const auto id = (ParamId) i;
        for (const auto& c : found.candidates)
            found.agreement[i] += (kParams[i].curve == Curve::choice ? juce::exactlyEqual(c.patch[i], best[i]) : std::abs(ParamCodec::toNorm(id, c.patch[i]) - ParamCodec::toNorm(id, best[i])) <= 0.1f) ? 1.0f / (float) n : 0.0f;
    }
    return stop ? std::nullopt : std::optional(std::move(found));
}

} // namespace ssv4
