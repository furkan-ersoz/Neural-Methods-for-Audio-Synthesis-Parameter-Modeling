#include "Dataset.h"
#include "Commit.gen.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <spawn.h>
#include <sstream>
#include <stdexcept>
#include <sys/file.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace ssv4::datagen {

namespace fs = std::filesystem;

namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

class File {
public:
    File(const fs::path& path, int flags) : path_(path), fd_(::open(path.c_str(), flags, 0644)) {
        if (fd_ < 0) stop("acilamadi");
    }
    ~File() { ::close(fd_); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    void write(const void* data, std::size_t size, std::uint64_t at) const {
        for (const char* p = (const char*) data; size > 0;) {
            const auto n = ::pwrite(fd_, p, size, (off_t) at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) stop("yazilamadi");
            p += n;
            at += (std::uint64_t) n;
            size -= (std::size_t) n;
        }
    }
    void read(void* data, std::size_t size, std::uint64_t at) const {
        for (char* p = (char*) data; size > 0;) {
            const auto n = ::pread(fd_, p, size, (off_t) at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) stop("okunamadi");
            p += n;
            at += (std::uint64_t) n;
            size -= (std::size_t) n;
        }
    }
    void sync() const { if (::fsync(fd_) != 0) stop("diske yazilamadi"); }
    bool lock() const { return ::flock(fd_, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK; } // some network disks have no locks

private:
    [[noreturn]] void stop(const char* what) const { fail(path_.string() + ": " + what + " (" + std::strerror(errno) + ")"); }
    fs::path path_;
    int fd_;
};

fs::path temporary(fs::path p) { return p += ".tmp"; }

std::uint64_t clipBytes(const Settings& s) { return (std::uint64_t) s.channels * kClipSamples * sizeof(std::int16_t); }
std::uint64_t firstClip(const Settings& s, std::uint64_t shard) { return shard * (std::uint64_t) s.clipsPerShard; }
std::uint64_t clipsIn(const Settings& s, std::uint64_t shard) { return std::min((std::uint64_t) s.clipsPerShard, s.clips - firstClip(s, shard)); }

std::uint64_t sizeOf(const fs::path& p) {
    std::error_code e;
    const auto n = fs::file_size(p, e);
    return e ? ~(std::uint64_t) 0 : n;
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

std::string number(double x) {
    char text[40];
    std::snprintf(text, sizeof text, "%.9g", x);
    return text;
}

std::string fields(std::initializer_list<std::tuple<const char*, const char*, int>> list) {
    std::string s;
    for (const auto& [name, type, count] : list) s += std::string(s.empty() ? "" : ", ") + "[\"" + name + "\", \"" + type + "\", " + std::to_string(count) + "]";
    return "[" + s + "]";
}

// Asks git itself. No git, or any error: not ignored.
bool gitIgnores(const fs::path& repo, const fs::path& path) {
    const std::string at = repo.string(), what = path.string();
    const char* const args[] = {"git", "-C", at.c_str(), "check-ignore", "-q", "--", what.c_str(), nullptr};
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t child = 0;
    const int failed = ::posix_spawnp(&child, "git", &files, nullptr, const_cast<char* const*>(args), environ);
    posix_spawn_file_actions_destroy(&files);
    if (failed != 0) return false;
    int status = 0;
    while (::waitpid(child, &status, 0) < 0) if (errno != EINTR) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void checkSettings(const Settings& s, const RunOptions& o) {
    if (s.out.empty()) fail("cikti klasoru verilmedi");
    if (s.clips == 0) fail("klip sayisi verilmedi");
    if (s.channels != 1 && s.channels != 2) fail("kanal sayisi 1 veya 2 olmali");
    if (s.clipsPerShard < 1 || o.threads < 1) fail("parca boyu ve thread sayisi en az 1 olmali");
    const auto place = fs::weakly_canonical(fs::absolute(s.out));
    for (auto p = place;; p = p.parent_path()) {
        if (fs::exists(p / ".git") && !gitIgnores(p, place)) fail(s.out.string() + ": bir git deposunun icinde ve git onu yok saymiyor, baska bir klasor sec");
        if (p == p.parent_path()) break;
    }
    if (!fs::exists(s.out)) return;
    if (!fs::is_directory(s.out)) fail(s.out.string() + ": klasor degil");
    if (fs::exists(s.out / "manifest.json")) {
        if (readText(s.out / "manifest.json") != manifestText(s)) fail(s.out.string() + ": icindeki set baska ayarlarla veya baska bir surumle uretilmis, manifest.json uyusmuyor");
        return;
    }
    for (const auto& e : fs::directory_iterator(s.out)) {
        const auto name = e.path().filename().string();
        if (name[0] != '.' && name != "manifest.json.tmp") fail(s.out.string() + ": bos degil ve bir veri seti de degil");
    }
}

void writeWavs(const Settings& s, const RunOptions& o, std::uint64_t shard) {
    const auto first = firstClip(s, shard), last = std::min(first + clipsIn(s, shard), o.wavs);
    if (first >= last) return;
    fs::create_directories(s.out / "wav");
    const File audio(shardFile(s, "audio", shard), O_RDONLY), labels(shardFile(s, "labels", shard), O_RDONLY);
    const auto channels = (std::size_t) s.channels;
    std::vector<std::int16_t> planar(channels * kClipSamples), frames(planar.size());
    for (auto i = first; i < last; ++i) {
        Label label;
        labels.read(&label, sizeof label, (i - first) * sizeof label);
        audio.read(planar.data(), clipBytes(s), (i - first) * clipBytes(s));
        for (std::size_t ch = 0; ch < channels; ++ch)
            for (std::size_t k = 0; k < (std::size_t) kClipSamples; ++k) frames[k * channels + ch] = planar[ch * kClipSamples + k];
        char name[64];
        std::snprintf(name, sizeof name, "%06llu_nota%d_%.2fs.wav", (unsigned long long) i, label.note, (double) label.duration);
        const auto bytes = (std::uint32_t) clipBytes(s);
        struct { char riff[4]; std::uint32_t size; char wave[8]; std::uint32_t format; std::uint16_t pcm, channels; std::uint32_t rate, byteRate; std::uint16_t frame, bits; char data[4]; std::uint32_t bytes; }
            header{{'R', 'I', 'F', 'F'}, 36 + bytes, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, (std::uint16_t) channels, kSampleRate, (std::uint32_t) (kSampleRate * 2 * s.channels), (std::uint16_t) (2 * channels), 16, {'d', 'a', 't', 'a'}, bytes};
        static_assert(sizeof header == 44);
        const File wav(s.out / "wav" / name, O_WRONLY | O_CREAT | O_TRUNC);
        wav.write(&header, sizeof header, 0);
        wav.write(frames.data(), bytes, sizeof header);
    }
}

void writeShard(const Settings& s, std::uint64_t shard, std::vector<std::unique_ptr<ClipMaker>>& makers) {
    const auto first = firstClip(s, shard), count = clipsIn(s, shard);
    const auto path = [&](const char* kind) { return shardFile(s, kind, shard); };
    std::vector<std::vector<Reject>> rejects(count);
    {
        const int flags = O_WRONLY | O_CREAT | O_TRUNC;
        const File audio(temporary(path("audio")), flags), labels(temporary(path("labels")), flags), rejected(temporary(path("rejects")), flags);
        std::atomic<std::uint64_t> next{0};
        std::mutex lock;
        std::exception_ptr error;
        std::vector<std::thread> threads;
        for (auto& maker : makers)
            threads.emplace_back([&, m = maker.get()] {
                try {
                    for (std::uint64_t i; (i = next++) < count;) {
                        auto clip = m->make(s.seed, first + i, s.character, s.channels);
                        audio.write(clip.audio.data(), clipBytes(s), i * clipBytes(s));
                        labels.write(&clip.label, sizeof(Label), i * sizeof(Label));
                        rejects[i] = std::move(clip.rejects);
                    }
                } catch (...) {
                    const std::lock_guard<std::mutex> hold(lock);
                    if (!error) error = std::current_exception();
                    next = count;
                }
            });
        for (auto& t : threads) t.join();
        if (error) std::rethrow_exception(error);
        std::uint64_t at = 0;
        for (const auto& r : rejects) {
            rejected.write(r.data(), r.size() * sizeof(Reject), at);
            at += r.size() * sizeof(Reject);
        }
        audio.sync();
        labels.sync();
        rejected.sync();
    }
    for (const char* kind : {"rejects", "audio", "labels"}) fs::rename(temporary(path(kind)), path(kind));
}

} // namespace

std::uint64_t numShards(const Settings& s) { return (s.clips + (std::uint64_t) s.clipsPerShard - 1) / (std::uint64_t) s.clipsPerShard; }

fs::path shardFile(const Settings& s, const char* kind, std::uint64_t shard) {
    char name[64];
    std::snprintf(name, sizeof name, "%s-%05llu.bin", kind, (unsigned long long) shard);
    return s.out / name;
}

bool shardIsDone(const Settings& s, std::uint64_t shard) {
    const auto count = clipsIn(s, shard);
    if (sizeOf(shardFile(s, "audio", shard)) != count * clipBytes(s) || sizeOf(shardFile(s, "labels", shard)) != count * sizeof(Label)) return false;
    std::vector<Label> labels(count);
    File(shardFile(s, "labels", shard), O_RDONLY).read(labels.data(), count * sizeof(Label), 0);
    std::uint64_t rejected = 0;
    for (const auto& l : labels) rejected += l.rejected;
    return sizeOf(shardFile(s, "rejects", shard)) == rejected * sizeof(Reject);
}

std::string manifestText(const Settings& s) {
    std::ostringstream o;
    o << "{\n  \"format\": \"ssv4-dataset\",\n  \"format_version\": 1,\n  \"synth\": \"SynthV4\",\n"
      << "  \"schema_version\": " << kSchemaVersion << ",\n  \"schema_digest\": \"" << kSchemaDigest << "\",\n  \"git_commit\": \"" << kCommit << "\",\n"
      << "  \"character\": \"" << kCharacters[(int) s.character].id << "\",\n  \"seed\": " << s.seed << ",\n  \"clips\": " << s.clips << ",\n  \"channels\": " << s.channels << ",\n"
      << "  \"clips_per_shard\": " << s.clipsPerShard << ",\n  \"shards\": " << numShards(s) << ",\n"
      << "  \"sample_rate\": " << kSampleRate << ",\n  \"clip_samples\": " << kClipSamples << ",\n  \"note_range\": [" << kLowestNote << ", " << kHighestNote << "],\n"
      << "  \"note_seconds\": [" << number(kShortestNote) << ", " << number(kLongestNote) << "],\n  \"velocity\": " << kVelocity << ",\n"
      << "  \"lowest_hz\": " << (s.character == Character::dataGen ? number(kLowestHz) : "null") << ",\n"
      << "  \"silent_dbfs\": " << kSilentDb << ",\n  \"silent_window_seconds\": " << kLoudWindow << ",\n  \"peak_dbfs\": " << kPeakDb << ",\n  \"full_scale\": 32768,\n"
      << "  \"audio_dtype\": \"<i2\",\n  \"audio_shape\": [\"clip\", \"channel\", \"sample\"],\n"
      << "  \"label_fields\": " << fields({{"seed", "<u8", 1}, {"note_seed", "<u4", 1}, {"rejected", "<u4", 1}, {"note", "<i4", 1}, {"duration", "<f4", 1}, {"gain", "<f4", 1}, {"level", "<f4", 1}, {"values", "<f4", kNumPatchParams}, {"knobs", "<f4", kNumPatchParams}, {"choices", "<i4", kNumChoices}}) << ",\n"
      << "  \"label_bytes\": " << sizeof(Label) << ",\n"
      << "  \"reject_fields\": " << fields({{"seed", "<u8", 1}, {"attempt", "<u4", 1}, {"cause", "<u4", 1}, {"note", "<i4", 1}, {"duration", "<f4", 1}, {"level", "<f4", 1}, {"values", "<f4", kNumPatchParams}}) << ",\n"
      << "  \"reject_bytes\": " << sizeof(Reject) << ",\n  \"reject_causes\": [";
    for (std::size_t i = 0; i < std::size(kCauseNames); ++i) o << (i ? ", " : "") << '"' << kCauseNames[i] << '"';
    o << "],\n  \"play_controls\": {";
    for (int i = kNumPatchParams; i < kNumParams; ++i) o << (i > kNumPatchParams ? ", " : "") << '"' << kParams[i].id << "\": " << number(kParams[i].def);
    o << "},\n  \"params\": [\n";
    for (int i = 0; i < kNumPatchParams; ++i) {
        const auto& p = kParams[i];
        o << "    {\"id\": \"" << p.id << "\", \"module\": \"" << p.module << "\", \"min\": " << number(p.min) << ", \"max\": " << number(p.max) << ", \"default\": " << number(p.def);
        if (p.curve == Curve::choice) {
            o << ", \"choices\": [";
            for (int k = 0; k < p.numChoices; ++k) o << (k ? ", " : "") << '"' << p.choices[k] << '"';
            o << ']';
        }
        o << (i + 1 < kNumPatchParams ? "},\n" : "}\n");
    }
    o << "  ]\n}\n";
    return o.str();
}

Space space(const Settings& s, const RunOptions& o) {
    std::uint64_t needed = std::min(o.wavs, s.clips) * (clipBytes(s) + 44);
    const bool started = fs::exists(s.out / "manifest.json");
    for (std::uint64_t i = 0; i < numShards(s); ++i)
        if (!started || !shardIsDone(s, i)) needed += clipsIn(s, i) * (clipBytes(s) + sizeof(Label) + sizeof(Reject));
    auto place = fs::weakly_canonical(fs::absolute(s.out));
    while (!fs::exists(place)) place = place.parent_path();
    return {needed, fs::space(place).available};
}

void generate(const Settings& s, const RunOptions& o) {
    checkSettings(s, o);
    const auto room = space(s, o);
    const auto gigabytes = [](std::uint64_t b) { char t[32]; std::snprintf(t, sizeof t, "%.2f GB", (double) b / 1e9); return std::string(t); };
    if (room.needed + room.needed / 50 > room.available) fail("disk yetmiyor: " + gigabytes(room.needed) + " gerekiyor, " + gigabytes(room.available) + " bos");

    fs::create_directories(s.out);
    const auto manifest = s.out / "manifest.json";
    if (!fs::exists(manifest)) {
        const auto text = manifestText(s);
        {
            const File f(temporary(manifest), O_WRONLY | O_CREAT | O_TRUNC);
            f.write(text.data(), text.size(), 0);
            f.sync();
        }
        fs::rename(temporary(manifest), manifest);
    }
    const File guard(manifest, O_RDONLY);
    if (!guard.lock()) fail(s.out.string() + ": baska bir uretim bu klasore yaziyor");

    std::vector<std::unique_ptr<ClipMaker>> makers;
    std::uint64_t made = 0, missing = 0;
    for (std::uint64_t i = 0; i < numShards(s); ++i) if (!shardIsDone(s, i)) missing += clipsIn(s, i);
    const auto start = std::chrono::steady_clock::now();
    for (std::uint64_t i = 0; i < numShards(s); ++i) {
        if (!shardIsDone(s, i)) {
            if (makers.empty()) for (std::uint64_t t = 0; t < std::min((std::uint64_t) o.threads, (std::uint64_t) s.clipsPerShard); ++t) makers.push_back(std::make_unique<ClipMaker>());
            writeShard(s, i, makers);
            made += clipsIn(s, i);
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), rate = (double) made / seconds;
            char line[160];
            std::snprintf(line, sizeof line, "parca %llu/%llu  %.1f klip/sn  kalan %.0f dk", (unsigned long long) i + 1, (unsigned long long) numShards(s), rate, (double) (missing - made) / rate / 60);
            o.say(line);
        }
        writeWavs(s, o, i);
    }
}

} // namespace ssv4::datagen
