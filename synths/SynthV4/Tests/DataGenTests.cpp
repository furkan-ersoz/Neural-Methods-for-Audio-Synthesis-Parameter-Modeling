#include "Dataset.h"
#include "EngineRig.h"
#include "TestFramework.h"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using namespace ssv4;
using namespace ssv4::datagen;
namespace fs = std::filesystem;

namespace {

constexpr int kThreads = 6;

struct Folder {
    Folder() {
        std::string name = (fs::temp_directory_path() / "ssv4-datagen-XXXXXX").string();
        if (mkdtemp(name.data()) == nullptr) std::abort();
        path = name;
    }
    ~Folder() { fs::remove_all(path); }
    fs::path path;
};

Settings settings(const fs::path& out, std::uint64_t clips, int channels = 1, int perShard = 20) {
    Settings s;
    s.out = out;
    s.clips = clips;
    s.seed = 5;
    s.channels = channels;
    s.clipsPerShard = perShard;
    return s;
}

RunOptions threads(int n) {
    RunOptions o;
    o.threads = n;
    return o;
}

template <class T> std::vector<T> load(const fs::path& p) {
    std::vector<T> v(fs::file_size(p) / sizeof(T));
    std::ifstream(p, std::ios::binary).read((char*) v.data(), (std::streamsize) (v.size() * sizeof(T)));
    return v;
}

std::map<std::string, std::vector<char>> files(const fs::path& folder) {
    std::map<std::string, std::vector<char>> all;
    for (const auto& e : fs::recursive_directory_iterator(folder))
        if (e.is_regular_file()) all[fs::relative(e.path(), folder).string()] = load<char>(e.path());
    return all;
}

void checkSameFiles(const fs::path& a, const fs::path& b) {
    const auto x = files(a), y = files(b);
    CHECK_EQ(x.size(), y.size());
    for (const auto& [name, data] : x) CHECK_MSG(y.count(name) == 1 && y.at(name) == data, name);
}

std::string errorOf(const Settings& s, const RunOptions& o = {}) {
    try { generate(s, o); } catch (const std::exception& e) { return e.what(); }
    return "";
}

bool same(const Clip& a, const Clip& b) { return std::memcmp(&a.label, &b.label, sizeof(Label)) == 0 && a.audio == b.audio; }

struct Set { std::vector<std::int16_t> audio; std::vector<Label> labels; std::vector<Reject> rejects; };
Set loadSet(const Settings& s) {
    Set all;
    const auto add = [](auto& to, auto from) { to.insert(to.end(), from.begin(), from.end()); };
    for (std::uint64_t i = 0; i < numShards(s); ++i) {
        add(all.audio, load<std::int16_t>(shardFile(s, "audio", i)));
        add(all.labels, load<Label>(shardFile(s, "labels", i)));
        add(all.rejects, load<Reject>(shardFile(s, "rejects", i)));
    }
    return all;
}

} // namespace

// Only the label and the engine are used here, not the generator's own playing code.
TEST(DataGen, labelReplaysTheSameSound) {
    const Folder folder;
    for (int channels : {1, 2}) {
        const auto s = settings(folder.path / std::to_string(channels), 40, channels);
        generate(s, threads(kThreads));
        const auto set = loadSet(s);
        CHECK_EQ(set.labels.size(), s.clips);
        const NoDenormals noDenormals;
        for (size_t i = 0; i < set.labels.size(); ++i) {
            const auto& label = set.labels[i];
            EngineRig rig;
            for (size_t k = 0; k < label.values.size(); ++k) rig.set((ParamId) k, label.values[k]);
            rig.engine->reset(label.noteSeed);
            const auto x = rig.play({{0, 0x90, label.note, 100}, {label.duration, 0x80, label.note, 0}}, 4.0);
            CHECK_EQ(x.left.size(), (size_t) kClipSamples);
            int different = 0;
            for (int ch = 0; ch < channels; ++ch)
                for (size_t k = 0; k < x.left.size(); ++k) {
                    const float v = channels == 1 ? 0.5f * (x.left[k] + x.right[k]) : ch == 0 ? x.left[k] : x.right[k];
                    different += std::lround((double) v * (double) label.gain * 32768.0) != set.audio[(i * (size_t) channels + (size_t) ch) * kClipSamples + k];
                }
            CHECK_MSG(different == 0, "klip " + std::to_string(i) + ": " + std::to_string(different) + " ornek farkli");
        }
    }
}

TEST(DataGen, threadsDoNotChangeTheFiles) {
    const Folder folder;
    const auto one = settings(folder.path / "1", 50), eight = settings(folder.path / "8", 50);
    generate(one, threads(1));
    generate(eight, threads(8));
    CHECK_EQ(numShards(one), 3u);
    checkSameFiles(one.out, eight.out);
}

TEST(DataGen, interruptedRunContinues) {
    const Folder folder;
    const auto whole = settings(folder.path / "whole", 90), broken = settings(folder.path / "broken", 90);
    auto options = threads(kThreads);
    options.wavs = 25;
    generate(whole, options);

    const pid_t child = fork();
    if (child == 0) {
        try { generate(broken, threads(1)); } catch (...) { _exit(1); }
        _exit(0);
    }
    for (int i = 0; i < 3000 && !fs::exists(shardFile(broken, "labels", 0)); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    kill(child, SIGKILL);
    int status = 0;
    waitpid(child, &status, 0);
    CHECK(WIFSIGNALED(status));
    CHECK(shardIsDone(broken, 0));
    CHECK(!shardIsDone(broken, 4));
    CHECK(fs::exists(shardFile(broken, "audio", 1).string() + ".tmp"));

    const auto before = fs::last_write_time(shardFile(broken, "audio", 0));
    generate(broken, options);
    CHECK(fs::last_write_time(shardFile(broken, "audio", 0)) == before); // finished shards are kept
    checkSameFiles(whole.out, broken.out);
}

TEST(DataGen, damagedShardsAreMadeAgain) {
    const Folder folder;
    const auto s = settings(folder.path / "set", 60);
    generate(s, threads(kThreads));
    const auto before = files(s.out);
    fs::resize_file(shardFile(s, "audio", 0), 1000);
    fs::resize_file(shardFile(s, "labels", 1), sizeof(Label));
    fs::rename(shardFile(s, "rejects", 2), folder.path / "moved");
    for (std::uint64_t i = 0; i < 3; ++i) CHECK(!shardIsDone(s, i));
    generate(s, threads(kThreads));
    CHECK(files(s.out) == before);
}

TEST(DataGen, smallSetIsTheStartOfALargeOne) {
    const Folder folder;
    const auto small = settings(folder.path / "small", 40), large = settings(folder.path / "large", 80);
    generate(small, threads(kThreads));
    generate(large, threads(kThreads));
    for (std::uint64_t i = 0; i < 2; ++i)
        for (const char* kind : {"audio", "labels", "rejects"}) CHECK_MSG(load<char>(shardFile(small, kind, i)) == load<char>(shardFile(large, kind, i)), kind);
}

TEST(DataGen, orderDoesNotMatter) {
    constexpr std::uint64_t count = 24;
    for (auto character : {Character::dataGen, Character::random, Character::pad}) { // pads end with long echoes and reverb
        ClipMaker used;
        std::vector<Clip> forward;
        for (std::uint64_t i = 0; i < count; ++i) forward.push_back(used.make(9, i, character, 2));
        for (std::uint64_t i = count; i-- > 0;) CHECK_MSG(same(used.make(9, i, character, 2), forward[i]), std::to_string(i));
        for (std::uint64_t i = 0; i < count; i += 4) {
            ClipMaker fresh;
            CHECK_MSG(same(fresh.make(9, i, character, 2), forward[i]), std::to_string(i));
        }
    }
}

TEST(DataGen, clipsAreHeardFiniteAndNotClipped) {
    const Folder folder;
    for (int channels : {1, 2}) {
        const auto s = settings(folder.path / std::to_string(channels), 300, channels, 100);
        generate(s, threads(kThreads));
        const auto set = loadSet(s);
        const auto size = (size_t) (channels * kClipSamples);
        for (size_t i = 0; i < set.labels.size(); ++i) {
            const auto& label = set.labels[i];
            CHECK(std::isfinite(label.gain) && label.gain > 0 && label.level >= -50);
            const auto* x = &set.audio[i * size];
            int peak = 0;
            for (size_t k = 0; k < size; ++k) peak = std::max(peak, std::abs((int) x[k]));
            CHECK_MSG(std::abs(peak - 29205) <= 1, std::to_string(i) + ": " + std::to_string(peak)); // -1 dBFS

            std::vector<double> sum((size_t) kClipSamples + 1); // the level measured again from what was written
            for (size_t k = 0; k < (size_t) kClipSamples; ++k) {
                const double v = (channels == 1 ? x[k] : 0.5 * (x[k] + x[k + (size_t) kClipSamples])) / 32768.0 / label.gain;
                sum[k + 1] = sum[k] + v * v;
            }
            double top = 0;
            for (size_t k = 17640; k < sum.size(); ++k) top = std::max(top, sum[k] - sum[k - 17640]);
            CHECK_MSG(std::abs(10 * std::log10(top / 17640) - label.level) < 0.05, std::to_string(i) + ": " + std::to_string(10 * std::log10(top / 17640)) + " / " + std::to_string(label.level));
        }
    }
}

TEST(DataGen, monoAndStereoAreTheSameSet) {
    const Folder folder;
    const auto mono = settings(folder.path / "mono", 60), stereo = settings(folder.path / "stereo", 60, 2);
    generate(mono, threads(kThreads));
    generate(stereo, threads(kThreads));
    const auto m = loadSet(mono), s = loadSet(stereo);
    CHECK_EQ(m.rejects.size(), s.rejects.size());
    CHECK(std::memcmp(m.rejects.data(), s.rejects.data(), m.rejects.size() * sizeof(Reject)) == 0);
    for (size_t i = 0; i < m.labels.size(); ++i) {
        auto label = s.labels[i];
        const double gainMono = m.labels[i].gain, gainStereo = label.gain;
        label.gain = m.labels[i].gain;
        CHECK_MSG(std::memcmp(&label, &m.labels[i], sizeof(Label)) == 0, std::to_string(i));
        const double rounding = (0.5 / gainMono + 0.5 / gainStereo) / 32768 * 1.0001;
        double worst = 0;
        for (size_t k = 0; k < (size_t) kClipSamples; ++k) {
            const auto* x = &s.audio[2 * i * kClipSamples + k];
            worst = std::max(worst, std::abs(0.5 * (x[0] + x[kClipSamples]) / 32768 / gainStereo - m.audio[i * kClipSamples + k] / 32768.0 / gainMono));
        }
        CHECK_MSG(worst <= rounding, std::to_string(i) + ": " + std::to_string(worst / rounding));
    }
}

TEST(DataGen, candidatesAreEven) {
    constexpr int draws = 30000;
    std::array<int, 61> notes{};
    std::array<int, 20> times{};
    Rng rng(4);
    for (int i = 0; i < draws; ++i) {
        const auto c = drawCandidate(Character::dataGen, rng);
        CHECK(c.note >= 24 && c.note <= 84 && c.duration >= 0.2f && c.duration <= 3.0f);
        ++notes[(size_t) (c.note - 24)];
        ++times[(size_t) std::min(19.0f, (c.duration - 0.2f) / 2.8f * 20)];
    }
    const auto even = [](const auto& bins) {
        const double expected = draws / (double) bins.size();
        for (int n : bins) CHECK_MSG(std::abs(n - expected) < 5 * std::sqrt(expected), std::to_string(n));
    };
    even(notes);
    even(times);
}

TEST(DataGen, rejectedCandidatesAreReplacedWhole) {
    const Folder folder;
    const auto s = settings(folder.path / "set", 200, 1, 100);
    generate(s, threads(kThreads));
    const auto set = loadSet(s);
    CHECK(!set.rejects.empty());
    size_t at = 0;
    for (const auto& label : set.labels) {
        Rng rng(label.seed); // the label must be what the clip's own seed gives after the rejected candidates
        for (std::uint32_t k = 0; k <= label.rejected; ++k) {
            const auto c = drawCandidate(Character::dataGen, rng);
            if (k == label.rejected) { CHECK(c.patch == label.values && c.note == label.note && c.duration == label.duration); break; }
            const auto& r = set.rejects[at++];
            CHECK(r.seed == label.seed && r.attempt == k);
            const bool low = fundamental(c) < 30;
            CHECK_EQ(r.cause == (std::uint32_t) Cause::tooLow, low);
            CHECK(low ? std::isnan(r.level) : r.level < -50 && r.cause < 4);
            CHECK(c.patch == r.values && c.note == r.note && c.duration == r.duration);
        }
    }
    CHECK_EQ(at, set.rejects.size());
}

TEST(DataGen, lowNotesAreLeftOutOnlyOfDataGen) {
    const auto hz = [](int note, float coarse, float fine) {
        Candidate c{{}, note, 1};
        c.patch[(size_t) ParamId::osc_a_coarse] = coarse;
        c.patch[(size_t) ParamId::osc_a_fine] = fine;
        return fundamental(c);
    };
    CHECK_NEAR(hz(69, 0, 0), 440, 1e-9);
    CHECK_NEAR(hz(60, -3, 0), 220, 1e-9);
    CHECK_NEAR(hz(24, -1, 0), 30.868, 0.001);
    CHECK(hz(24, -1, -50) < 30 && hz(24, -1, -48) > 30 && hz(24, -2, 0) < 30);

    ClipMaker maker;
    int low = 0;
    for (std::uint64_t i = 0; i < 100; ++i) {
        const auto label = maker.make(5, i, Character::dataGen, 1).label;
        CHECK(fundamental({label.values, label.note, label.duration}) >= 30);
        const auto clip = maker.make(5, i, Character::random, 1);
        low += fundamental({clip.label.values, clip.label.note, clip.label.duration}) < 30;
        for (const auto& r : clip.rejects) CHECK(r.cause != (std::uint32_t) Cause::tooLow);
    }
    CHECK(low > 0);

    auto s = settings("unused", 1);
    CHECK(manifestText(s).find("\"lowest_hz\": 30,") != std::string::npos);
    s.character = Character::random;
    CHECK(manifestText(s).find("\"lowest_hz\": null,") != std::string::npos);
}

TEST(DataGen, everyClipHasItsOwnNoise) {
    std::map<std::uint32_t, int> seeds;
    ClipMaker maker;
    for (std::uint64_t i = 0; i < 100; ++i) ++seeds[maker.make(1, i, Character::dataGen, 1).label.noteSeed];
    CHECK_EQ(seeds.size(), 100u);
}

TEST(DataGen, writesIntoARepoOnlyWhereGitIgnores) {
    const Folder folder;
    const auto repo = folder.path / "a repo";
    fs::create_directories(repo / "local");
    CHECK_EQ(std::system(("git init -q '" + repo.string() + "'").c_str()), 0);
    std::ofstream(repo / "local" / ".gitignore") << "*\n";
    const auto tracked = settings(repo / "sets" / "x", 5), ignored = settings(repo / "local" / "data" / "x", 5);
    CHECK(errorOf(tracked).find("git") != std::string::npos);
    CHECK(!fs::exists(repo / "sets"));
    CHECK_EQ(errorOf(ignored), std::string());
    CHECK(shardIsDone(ignored, 0));
}

TEST(DataGen, refusesWhatItCannotDo) {
    const Folder folder;
    const auto s = settings(folder.path / "set", 20);
    generate(s, threads(kThreads));
    for (auto change : std::vector<std::function<void(Settings&)>>{[](Settings& x) { x.seed = 6; }, [](Settings& x) { x.channels = 2; }, [](Settings& x) { x.clips = 21; }, [](Settings& x) { x.character = Character::pad; }}) {
        auto other = s;
        change(other);
        CHECK(errorOf(other).find("uyusmuyor") != std::string::npos);
    }

    const auto inRepo = settings(folder.path / "repo" / "a" / "b", 20);
    fs::create_directories(folder.path / "repo" / ".git");
    CHECK(errorOf(inRepo).find("git") != std::string::npos);
    CHECK(!fs::exists(folder.path / "repo" / "a"));

    fs::create_directories(folder.path / "full");
    std::ofstream(folder.path / "full" / "important.txt") << "x";
    CHECK(errorOf(settings(folder.path / "full", 20)).find("bos degil") != std::string::npos);

    const auto huge = settings(folder.path / "huge", 1000000000, 1, 1000000);
    CHECK(errorOf(huge).find("disk yetmiyor") != std::string::npos);
    CHECK(!fs::exists(huge.out));
}

TEST(DataGen, writesTheFirstClipsAsWav) {
    const Folder folder;
    const auto s = settings(folder.path / "set", 40, 2);
    auto o = threads(kThreads);
    o.wavs = 23;
    generate(s, o);
    const auto set = loadSet(s);
    std::map<std::string, std::vector<std::int16_t>> wavs;
    for (const auto& e : fs::directory_iterator(s.out / "wav")) wavs[e.path().filename().string()] = load<std::int16_t>(e.path());
    CHECK_EQ(wavs.size(), 23u);
    size_t i = 0;
    for (const auto& [name, x] : wavs) {
        CHECK_EQ(x.size(), 22 + 2 * (size_t) kClipSamples);
        for (size_t k = 0; k < (size_t) kClipSamples; k += 97)
            CHECK(x[22 + 2 * k] == set.audio[2 * i * kClipSamples + k] && x[23 + 2 * k] == set.audio[(2 * i + 1) * kClipSamples + k]);
        ++i;
    }
}

// Called by test_reader.py: makes two small sets and says in text what must be read from them.
TEST(DataGenDump, writeForPython) {
    const char* folder = std::getenv("SSV4_DUMP");
    if (folder == nullptr) return;
    for (int channels : {1, 2}) {
        const auto s = settings(fs::path(folder) / (channels == 1 ? "mono" : "stereo"), 45, channels);
        generate(s, threads(kThreads));
        std::FILE* f = std::fopen((s.out.string() + ".txt").c_str(), "w");
        ClipMaker maker;
        for (std::uint64_t i = 0; i < s.clips; ++i) {
            const auto clip = maker.make(s.seed, i, s.character, channels);
            const auto& l = clip.label;
            std::uint64_t hash = 1469598103934665603u;
            for (size_t k = 0; k < clip.audio.size(); k += 101) hash = (hash ^ (std::uint16_t) clip.audio[k]) * 1099511628211u;
            std::fprintf(f, "%llu %u %u %d %a %a %a", (unsigned long long) l.seed, l.noteSeed, l.rejected, l.note, (double) l.duration, (double) l.gain, (double) l.level);
            for (float v : l.values) std::fprintf(f, " %a", (double) v);
            for (float v : l.knobs) std::fprintf(f, " %a", (double) v);
            for (int v : l.choices) std::fprintf(f, " %d", v);
            std::fprintf(f, " %llu\n", (unsigned long long) hash);
        }
        std::fclose(f);
    }
}
