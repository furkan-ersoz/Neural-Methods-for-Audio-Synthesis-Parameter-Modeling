// The plugin's own search on files:
//   SynthV4Match MODEL_FOLDER JOBS [NOISE [TARGETS]]
// MODEL_FOLDER "bundled" is the one the plugin itself would use from where this program lies.
// JOBS holds one "note noteSeed path" per line, note -1: detect it as the plugin does. NOISE holds the normal numbers of
// every job as float32; without it, or with "-", they are drawn like in the plugin. TARGETS is a file that gets the sound
// of every job as the model heard it (4 s, mono, float32). Prints one JSON object per job.
#include "Model/PatchMatch.h"
#include "Model/TargetAudio.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#if JUCE_MAC
 #include <mach/mach.h>
#endif

using namespace ssv4;

namespace {

double megabytes([[maybe_unused]] bool peak) {
#if JUCE_MAC
    task_vm_info_data_t info{};
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &n) != KERN_SUCCESS) return 0;
    return (double) (peak ? (juce::uint64) info.ledger_phys_footprint_peak : info.phys_footprint) / 1e6;
#else
    return 0; // only measured on macOS
#endif
}

} // namespace

int main(int argc, char** argv) try {
    if (argc < 3) throw std::runtime_error("SynthV4Match MODEL_FOLDER JOBS [NOISE [TARGETS]]");
    PatchModel::Spec spec;
    const auto folder = juce::String(argv[1]) == "bundled" ? PatchModel::bundledFolder() : juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[1]));
    if (const auto reason = PatchModel::read(folder, spec); reason.isNotEmpty()) throw std::runtime_error(reason.toStdString());
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const double before = megabytes(false), begun = juce::Time::getMillisecondCounterHiRes();
    const auto model = PatchModel::open(spec);
    std::fprintf(stderr, "{\"open_seconds\": %.3f, \"before_mb\": %.0f, \"open_mb\": %.0f}\n", (juce::Time::getMillisecondCounterHiRes() - begun) * 0.001, before, megabytes(false));

    std::ifstream jobs(argv[2]), numbers;
    const bool given = argc > 3 && std::string(argv[3]) != "-";
    if (given) numbers.open(argv[3], std::ios::binary);
    std::ofstream heard;
    if (argc > 4) heard.open(argv[4], std::ios::binary);
    std::string line;
    for (std::uint64_t i = 0; std::getline(jobs, line); ++i) {
        int note = 0, from = 0;
        unsigned noteSeed = 0;
        if (std::sscanf(line.c_str(), "%d %u %n", &note, &noteSeed, &from) < 2) throw std::runtime_error("bad job: " + line);
        const auto data = TargetSound::read(formats, juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(line.c_str() + from)));
        if (data == nullptr) throw std::runtime_error("cannot read " + line);
        const auto target = prepareTarget(data->mono, data->rate, spec.sampleRate, spec.samples, spec.peakDb);
        if (target.sound.empty()) throw std::runtime_error("silent: " + line);
        if (argc > 4) heard.write((const char*) target.sound.data(), (std::streamsize) (target.sound.size() * sizeof(float)));
        auto noise = PatchModel::noise(spec, i);
        if (given && !numbers.read((char*) noise.data(), (std::streamsize) (noise.size() * sizeof(float)))) throw std::runtime_error("not enough noise");
        const int used = spec.playable(note < 0 ? data->note : note);
        const std::atomic<bool> stop{false};
        const auto found = model->search(target.sound, used, noise, noteSeed, [](PatchModel::Stage, int) {}, stop);
        std::printf("{\"note\": %d, \"detected\": %d, \"skipped\": %.6f, \"best\": %d, \"took\": [%.4f, %.4f, %.4f, %.4f], \"candidates\": [", used, data->note, target.skipped, (int) found->best,
                    found->took.encoder, found->took.steps, found->took.play, found->took.distance);
        for (size_t c = 0; c < found->candidates.size(); ++c) {
            const auto& one = found->candidates[c];
            std::printf("%s{\"db\": %.6f, \"seconds\": %.9g, \"values\": [", c ? ", " : "", std::isfinite(one.db) ? (double) one.db : 1e9, (double) one.seconds);
            for (size_t k = 0; k < one.patch.size(); ++k) std::printf("%s%.9g", k ? ", " : "", (double) one.patch[k]);
            std::printf("]}");
        }
        std::printf("]}\n");
        std::fflush(stdout);
    }
    std::fprintf(stderr, "{\"after_mb\": %.0f, \"peak_mb\": %.0f}\n", megabytes(false), megabytes(true));
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "HATA: %s\n", e.what());
    return 1;
}
