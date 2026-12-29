// Runs the plugin the way a DAW with a sound card does and writes down what happens, to see whether a search in the
// background disturbs the sound:
//   SynthV4Realtime MODEL_FOLDER play|search|heavy BLOCK SECONDS OUT [TARGET [film|bare]]
// One thread asks for BLOCK samples at 44.1 kHz whenever the clock says so, with the scheduling class macOS gives audio
// threads. The editor is refreshed and painted 30 times a second on the main thread. "play" only plays chords, "search"
// also searches for TARGET over and over, "heavy" does that with 16 voices of the factory preset that costs most.
// The audio thread writes into memory that was allocated before it started. OUT.json holds every block, OUT.f32 the
// stereo sound; "film" searches once and also writes every painted frame to OUT.bgra. "bare" keeps only the block times,
// which shows what the tracing itself costs. macOS only.
#include "GuiRig.h"
#include <chrono>
#include <fstream>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <map>
#include <pthread.h>
#include <sys/sysctl.h>

namespace {

constexpr double kRate = 44100;
constexpr int kFps = 30;

double now() {
    static const double tick = [] { mach_timebase_info_data_t t; mach_timebase_info(&t); return 1e-9 * t.numer / t.denom; }();
    return (double) mach_absolute_time() * tick;
}
void sleepUntil(double seconds) {
    static const double tick = [] { mach_timebase_info_data_t t; mach_timebase_info(&t); return 1e-9 * t.numer / t.denom; }();
    mach_wait_until((std::uint64_t) (seconds / tick));
}

struct Note { double at; int note, velocity; };

// 16 different notes; every eighth of a second the oldest is let go and played again, so 16 voices keep sounding.
std::vector<Note> sixteenVoices(double seconds) {
    std::vector<Note> all;
    const auto pitch = [](int i) { return 36 + 3 * (i % 16); };
    for (int i = 0; i < 16; ++i) all.push_back({0.01, pitch(i), 100});
    for (int i = 0; 1.0 + i * 0.125 < seconds; ++i) {
        all.push_back({1.0 + i * 0.125, pitch(i), 0});
        all.push_back({1.0 + i * 0.125, pitch(i), 100});
    }
    return all;
}

std::vector<Note> chords(double seconds) {
    static constexpr int kChords[4][4] = {{45, 57, 60, 64}, {41, 57, 60, 65}, {48, 55, 60, 64}, {43, 55, 59, 62}};
    std::vector<Note> all;
    for (int i = 0; i * 1.0 < seconds; ++i)
        for (int n : kChords[(i / 2) % 4]) {
            all.push_back({i * 1.0 + 0.01, n, 96});
            all.push_back({i * 1.0 + 0.80, n, 0});
        }
    std::stable_sort(all.begin(), all.end(), [](const Note& a, const Note& b) { return a.at < b.at; });
    return all;
}

struct AudioThread final : juce::Thread {
    AudioThread(PluginProcessor& p, int blockSize, double seconds, std::vector<Note> n, bool keepSound)
        : Thread("Audio"), plugin(p), block(blockSize), blocks((int) (seconds * kRate / blockSize)), notes(std::move(n)), audio(2, blockSize) {
        due.resize((size_t) blocks); began.resize((size_t) blocks); took.resize((size_t) blocks);
        if (keepSound) sound.resize((size_t) blocks * (size_t) block * 2);
        midi.ensureSize(4096);
    }
    void run() override {
        const double period = block / kRate, start = now() + 0.02;
        begin = start;
        size_t next = 0;
        for (int b = 0; b < blocks; ++b) {
            const auto i = (size_t) b;
            due[i] = start + b * period;
            for (; next < notes.size() && notes[next].at < (b + 1) * period; ++next) {
                const int at = juce::jlimit(0, block - 1, (int) ((notes[next].at - b * period) * kRate));
                const auto& n = notes[next];
                midi.addEvent(n.velocity > 0 ? juce::MidiMessage::noteOn(1, n.note, (juce::uint8) n.velocity) : juce::MidiMessage::noteOff(1, n.note), at);
            }
            if (now() < due[i]) sleepUntil(due[i]);
            began[i] = now();
            plugin.processBlock(audio, midi);
            took[i] = now() - began[i];
            midi.clear();
            if (!sound.empty()) for (int k = 0; k < block; ++k) for (int c = 0; c < 2; ++c) sound[(i * (size_t) block + (size_t) k) * 2 + (size_t) c] = audio.getSample(c, k);
            done = b + 1;
        }
    }
    PluginProcessor& plugin;
    const int block, blocks;
    const std::vector<Note> notes;
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer midi;
    std::vector<double> due, began, took;
    std::vector<float> sound;
    std::atomic<double> begin{0};
    std::atomic<int> done{0};
};

// Every 10 ms: which threads the process has, and how much each of them has run since the last look.
struct Watcher final : juce::Thread {
    struct Seen { std::string name; double first; };
    struct Sample { double at; int threads; std::vector<std::pair<std::uint64_t, float>> busy; };
    Watcher() : Thread("Trace") { samples.reserve(20000); }
    void run() override {
        std::map<std::uint64_t, double> before;
        for (double at = now(); !threadShouldExit(); sleepUntil(at += 0.01)) {
            thread_act_array_t list;
            mach_msg_type_number_t n = 0;
            if (task_threads(mach_task_self(), &list, &n) != KERN_SUCCESS) continue;
            Sample s{now(), (int) n, {}};
            for (unsigned i = 0; i < n; ++i) {
                thread_identifier_info_data_t id;
                thread_extended_info_data_t info;
                mach_msg_type_number_t a = THREAD_IDENTIFIER_INFO_COUNT, b = THREAD_EXTENDED_INFO_COUNT;
                if (thread_info(list[i], THREAD_IDENTIFIER_INFO, (thread_info_t) &id, &a) == KERN_SUCCESS && thread_info(list[i], THREAD_EXTENDED_INFO, (thread_info_t) &info, &b) == KERN_SUCCESS) {
                    const double used = 1e-9 * (double) (info.pth_user_time + info.pth_system_time);
                    const auto old = before.find(id.thread_id);
                    if (old == before.end()) seen[id.thread_id] = {info.pth_name, s.at};
                    const double more = used - (old == before.end() ? 0.0 : old->second);
                    before[id.thread_id] = used;
                    if (more > 1e-5) s.busy.push_back({id.thread_id, (float) more});
                }
                mach_port_deallocate(mach_task_self(), list[i]);
            }
            vm_deallocate(mach_task_self(), (vm_address_t) list, n * sizeof(thread_act_t));
            samples.push_back(std::move(s));
        }
    }
    std::map<std::uint64_t, Seen> seen;
    std::vector<Sample> samples;
};

int costliest(Rig& rig, double* cost) {
    int best = 0;
    *cost = 0;
    for (int i = 0; i < (int) rig.plugin.presets().entries().size(); ++i) {
        rig.plugin.presets().load(i);
        rig.settle();
        juce::MidiBuffer midi;
        for (int k = 0; k < 16; ++k) midi.addEvent(juce::MidiMessage::noteOn(1, 36 + 3 * k, (juce::uint8) 100), 0);
        const double begun = now();
        for (int b = 0; b < 40; ++b) { rig.plugin.processBlock(rig.audio, midi); midi.clear(); }
        const double took = now() - begun;
        if (took > *cost) { *cost = took; best = i; }
        rig.plugin.reset();
    }
    *cost /= 40 * 512 / kRate;
    return best;
}

juce::String text(const char* name) {
    char value[128] = {};
    size_t size = sizeof value;
    sysctlbyname(name, value, &size, nullptr, 0);
    return value;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 6) { std::fprintf(stderr, "SynthV4Realtime MODEL_FOLDER play|search|heavy BLOCK SECONDS OUT [TARGET [film|bare]]\n"); return 2; }
    const juce::String mode = argv[2], out = argv[5], extra = argc > 7 ? argv[7] : "";
    const int block = std::atoi(argv[3]);
    const double seconds = std::atof(argv[4]);
    const bool searching = mode != "play", heavy = mode == "heavy", film = extra == "film", bare = extra == "bare";
    const auto here = juce::File::getCurrentWorkingDirectory();

    Rig rig(here.getChildFile(argv[1]));
    auto& plugin = rig.plugin;
    double cost = 0;
    int preset = 0;
    if (heavy) preset = costliest(rig, &cost);
    else for (int i = 0; i < (int) plugin.presets().entries().size(); ++i) if (plugin.presets().entries()[(size_t) i].category == "Key") { preset = i; break; }
    plugin.presets().load(preset);
    rig.settle();
    plugin.setPlayConfigDetails(0, 2, kRate, block);
    plugin.prepareToPlay(kRate, block);

    struct Stage { double at; int status, step; };
    struct Search { double asked = 0, done = 0, encoder = 0, steps = 0, play = 0, distance = 0, db = 0; int note = 0; };
    struct Row { double at; std::array<float, kNumPatchParams> values; int voices; };
    std::vector<Stage> stages;
    std::vector<Search> searches;
    std::vector<Row> rows;
    std::unique_ptr<std::ofstream> frames;
    if (film) frames = std::make_unique<std::ofstream>((out + ".bgra").toStdString(), std::ios::binary);

    AudioThread audio(plugin, block, seconds, heavy ? sixteenVoices(seconds) : chords(seconds), !bare);
    Watcher watcher;
    if (!bare) watcher.startThread(juce::Thread::Priority::high);
    const double period = block / kRate;
    if (!audio.startRealtimeThread(juce::Thread::RealtimeOptions{}.withPeriodMs(period * 1000).withProcessingTimeMs(period * 500).withMaximumProcessingTimeMs(period * 1000))) { std::fprintf(stderr, "no real-time thread\n"); return 1; }
    while (audio.done == 0) juce::Thread::sleep(1);
    const double begin = audio.begin;

    double askAt = searching ? 2.0 : 1e9;
    long voices = 0, paints = 0;
    int width = 0, height = 0;
    double paintTime = 0;
    for (int frame = 0; audio.done < audio.blocks; ++frame) {
        const double due = begin + (double) frame / kFps;
        rig.pump((int) std::max(1.0, (due - now()) * 1000));
        const double at = now() - begin;
        rig.editor->refresh(rig.now = 1000 + at);
        const auto& flow = plugin.neuralFlow();
        if (stages.empty() || stages.back().status != (int) flow.status() || stages.back().step != flow.step()) stages.push_back({at, (int) flow.status(), flow.step()});
        if (!searches.empty() && searches.back().done <= 0 && plugin.match().result()) {
            const auto& r = *plugin.match().result();
            auto& s = searches.back();
            s = {s.asked, at, r.found.took.encoder, r.found.took.steps, r.found.took.play, r.found.took.distance, r.found.candidates[r.found.best].db, r.note};
            askAt = film ? 1e9 : at + 2.0;
            if (heavy) plugin.presets().load(preset);
        }
        if (at >= askAt && !flow.running()) {
            askAt = 1e9;
            searches.push_back({at});
            if (plugin.target().data() == nullptr) plugin.target().load(here.getChildFile(argv[6]));
            else plugin.match().again();
        }
        if (!bare) {
            Row row{at, {}, plugin.ui().front().voices};
            for (int i = 0; i < kNumPatchParams; ++i) row.values[(size_t) i] = ParamCodec::toNorm((ParamId) i, plugin.value((ParamId) i));
            rows.push_back(row);
        }
        voices += plugin.ui().front().voices;
        const double painting = now();
        const auto picture = rig.editor->createComponentSnapshot(rig.editor->getLocalBounds(), true, 1.0f);
        paintTime += now() - painting;
        ++paints;
        if (frames != nullptr) {
            const juce::Image::BitmapData data(picture, juce::Image::BitmapData::readOnly);
            width = data.width; height = data.height;
            if (data.pixelStride != 4) { std::fprintf(stderr, "unexpected pixels\n"); return 1; }
            for (int y = 0; y < height; ++y) frames->write((const char*) data.getLinePointer(y), width * 4);
        }
        if (flow.status() == NeuralFlow::Status::noModel) { std::fprintf(stderr, "%s\n", flow.reason().c_str()); return 1; }
    }
    audio.waitForThreadToExit(5000);
    watcher.stopThread(5000);
    plugin.match().cancel();

    auto sorted = audio.took;
    std::sort(sorted.begin(), sorted.end());
    const auto part = [&](double q) { return 1e6 * sorted[(size_t) std::min((double) sorted.size() - 1, q * (double) sorted.size())]; };
    int over = 0, late = 0;
    double lateMost = 0;
    for (size_t i = 0; i < audio.took.size(); ++i) {
        over += audio.took[i] > period;
        late += audio.began[i] + audio.took[i] > audio.due[i] + period;
        lateMost = std::max(lateMost, audio.began[i] - audio.due[i]);
    }
    int finished = 0;
    double busy = 0;
    for (const auto& s : searches) if (s.done > 0) { ++finished; busy += s.done - s.asked; }

    std::ofstream f((out + ".json").toStdString());
    f << "{\"machine\": \"" << text("machdep.cpu.brand_string") << "\", \"cores\": \"" << juce::SystemStats::getNumPhysicalCpus() << "\", \"os\": \"" << text("kern.osproductversion") << "\", \"mode\": \"" << mode << "\", \"traced\": " << (bare ? "false" : "true")
      << ", \"preset\": \"" << plugin.presets().entries()[(size_t) preset].name << "\", \"block\": " << block << ", \"budget_us\": " << period * 1e6 << ", \"seconds\": " << audio.blocks * period << ", \"blocks\": " << audio.blocks
      << ", \"median_us\": " << part(0.5) << ", \"p99_us\": " << part(0.99) << ", \"p999_us\": " << part(0.999) << ", \"max_us\": " << 1e6 * sorted.back() << ", \"over_budget\": " << over << ", \"missed_deadline\": " << late << ", \"latest_start_us\": " << 1e6 * lateMost
      << ", \"voices_mean\": " << (double) voices / (double) paints << ", \"paint_ms\": " << 1000 * paintTime / (double) paints << ", \"frames\": " << paints << ", \"width\": " << width << ", \"height\": " << height
      << ", \"searches\": [";
    for (size_t i = 0; i < searches.size(); ++i) { const auto& s = searches[i]; f << (i ? ", " : "") << "{\"asked\": " << s.asked << ", \"done\": " << s.done << ", \"encoder\": " << s.encoder << ", \"steps\": " << s.steps << ", \"play\": " << s.play << ", \"distance\": " << s.distance << ", \"db\": " << s.db << ", \"note\": " << s.note << "}"; }
    f << "], \"search_seconds_mean\": " << (finished ? busy / finished : 0) << ", \"searches_done\": " << finished << ", \"stages\": [";
    for (size_t i = 0; i < stages.size(); ++i) f << (i ? ", " : "") << "[" << stages[i].at << ", " << stages[i].status << ", " << stages[i].step << "]";
    f << "], \"start_us\": [";
    for (size_t i = 0; i < audio.took.size(); ++i) f << (i ? "," : "") << (long) std::lround(1e6 * (audio.began[i] - begin));
    f << "], \"took_us\": [";
    for (size_t i = 0; i < audio.took.size(); ++i) f << (i ? "," : "") << juce::String(1e6 * audio.took[i], 1);
    f << "], \"threads\": {";
    bool first = true;
    for (const auto& [id, t] : watcher.seen) { f << (first ? "" : ", ") << "\"" << id << "\": [\"" << t.name << "\", " << t.first - begin << "]"; first = false; }
    f << "}, \"samples\": [";
    for (size_t i = 0; i < watcher.samples.size(); ++i) {
        const auto& s = watcher.samples[i];
        f << (i ? ", " : "") << "[" << s.at - begin << ", " << s.threads << ", {";
        for (size_t k = 0; k < s.busy.size(); ++k) f << (k ? ", " : "") << "\"" << s.busy[k].first << "\": " << juce::String(1000 * s.busy[k].second, 2);
        f << "}]";
    }
    f << "], \"params\": [";
    for (int i = 0; i < kNumPatchParams; ++i) f << (i ? ", " : "") << "\"" << kParams[i].id << "\"";
    f << "], \"rows\": [";
    for (size_t i = 0; i < rows.size(); ++i) {
        f << (i ? ", " : "") << "[" << rows[i].at << ", " << rows[i].voices;
        for (float v : rows[i].values) f << ", " << juce::String(v, 4);
        f << "]";
    }
    f << "]}\n";
    if (!bare) std::ofstream((out + ".f32").toStdString(), std::ios::binary).write((const char*) audio.sound.data(), (std::streamsize) (audio.sound.size() * 4));
    std::printf("%-6s %4d %s blocks %6d  budget %.0f us  median %.0f  p99 %.0f  p99.9 %.0f  max %.0f us  over %d  missed %d  voices %.1f  searches %d of %.2f s  (%s%s)\n", mode.toRawUTF8(), block, bare ? "bare  " : "traced", audio.blocks, period * 1e6,
                part(0.5), part(0.99), part(0.999), 1e6 * sorted.back(), over, late, (double) voices / (double) paints, finished, finished ? busy / finished : 0.0, plugin.presets().entries()[(size_t) preset].name.toRawUTF8(), heavy ? (", " + juce::String(100 * cost, 0) + " % of one core at 512").toRawUTF8() : "");
    return 0;
}
