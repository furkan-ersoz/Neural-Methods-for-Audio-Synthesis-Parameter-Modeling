#include "Clip.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

using namespace ssv4;
using namespace ssv4::datagen;

namespace {

constexpr const char* kUsage =
    "SynthV4Render --jobs DOSYA --out DOSYA [--channels 1|2] [--threads N]\n"
    "  DOSYA (is):    64 harf sema ozeti, sonra her ses icin Job\n"
    "  DOSYA (cikti): her ses icin gain ve level (float32), sonra int16 sesler [ses, kanal, ornek]\n";

struct Job {
    std::uint32_t noteSeed;
    std::int32_t note;
    float duration;
    std::array<float, kNumPatchParams> values;
};
static_assert(sizeof(Job) == 4 * (3 + kNumPatchParams));

std::vector<Job> readJobs(const std::string& path) {
    const std::size_t head = std::strlen(kSchemaDigest);
    std::ifstream in(path, std::ios::binary);
    std::string digest(head, ' ');
    if (!in.read(digest.data(), (std::streamsize) head)) throw std::runtime_error(path + ": okunamadi");
    if (digest != kSchemaDigest) throw std::runtime_error(path + ": baska bir parametre semasiyla yazilmis");
    const auto bytes = std::filesystem::file_size(path) - head;
    if (bytes == 0 || bytes % sizeof(Job) != 0) throw std::runtime_error(path + ": boyu yanlis");
    std::vector<Job> jobs(bytes / sizeof(Job));
    in.read((char*) jobs.data(), (std::streamsize) bytes);
    for (const auto& j : jobs)
        if (j.note < 0 || j.note > 127 || !(j.duration >= 0 && j.duration <= (float) kClipSamples / kSampleRate)) throw std::runtime_error(path + ": nota veya sure aralik disinda");
    return jobs;
}

} // namespace

int main(int argc, char** argv) try {
    std::string source, target;
    int channels = 1, threads = (int) std::max(1u, std::thread::hardware_concurrency());
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string name = argv[i], value = argv[i + 1];
        if (name == "--jobs") source = value;
        else if (name == "--out") target = value;
        else if (name == "--channels") channels = std::stoi(value);
        else if (name == "--threads") threads = std::stoi(value);
        else throw std::runtime_error("bilinmeyen secenek: " + name);
    }
    if (argc % 2 == 0 || source.empty() || target.empty() || channels < 1 || channels > 2 || threads < 1) { std::fprintf(stderr, "%s", kUsage); return 2; }

    const auto jobs = readJobs(source);
    std::ofstream out(target, std::ios::binary);
    std::atomic<std::size_t> next{0};
    std::mutex lock;
    std::exception_ptr error;
    std::vector<std::thread> workers;
    for (std::size_t t = 0; t < std::min((std::size_t) threads, jobs.size()); ++t)
        workers.emplace_back([&] {
            try {
                ClipMaker maker;
                for (std::size_t i; (i = next++) < jobs.size();) {
                    const auto& j = jobs[i];
                    const auto sound = maker.render({j.values, j.note, j.duration}, j.noteSeed, channels);
                    const float info[] = {sound.gain, sound.level};
                    const std::lock_guard<std::mutex> hold(lock);
                    out.seekp((std::streamoff) (i * sizeof info));
                    out.write((const char*) info, sizeof info);
                    const auto bytes = sound.audio.size() * sizeof(std::int16_t);
                    out.seekp((std::streamoff) (jobs.size() * sizeof info + i * bytes));
                    out.write((const char*) sound.audio.data(), (std::streamsize) bytes);
                }
            } catch (...) {
                const std::lock_guard<std::mutex> hold(lock);
                if (!error) error = std::current_exception();
                next = jobs.size();
            }
        });
    for (auto& w : workers) w.join();
    if (error) std::rethrow_exception(error);
    out.close();
    if (!out) throw std::runtime_error(target + ": yazilamadi");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "HATA: %s\n", e.what());
    return 1;
}
