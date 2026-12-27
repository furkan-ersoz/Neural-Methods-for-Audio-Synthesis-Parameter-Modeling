#include "Dataset.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <thread>

using namespace ssv4;
using namespace ssv4::datagen;

namespace {

constexpr const char* kUsage =
    "SynthV4DataGen --out KLASOR --clips N [secenekler]\n"
    "  --out KLASOR           cikti klasoru; git deposunun icindeyse git'in yok saydigi bir yer olmali\n"
    "  --clips N              klip sayisi\n"
    "  --seed N               ana seed (1)\n"
    "  --channels mono|stereo (mono)\n"
    "  --character AD         random, datagen, bass, lead, pad (datagen)\n"
    "  --threads N            (makinedeki cekirdek sayisi)\n"
    "  --wav N                ilk N klibi wav/ altina WAV olarak da yaz (0)\n"
    "  --dry-run              yalnizca gereken alani goster\n"
    "Yarida kesilen uretim ayni komutla kaldigi parcadan devam eder.\n";

std::uint64_t whole(const char* name, const std::string& text) {
    if (text.empty() || text.size() > 19 || text.find_first_not_of("0123456789") != std::string::npos) throw std::runtime_error(std::string(name) + ": sayi bekleniyordu: " + text);
    return std::strtoull(text.c_str(), nullptr, 10);
}

} // namespace

int main(int argc, char** argv) try {
    Settings s;
    RunOptions o;
    o.threads = (int) std::max(1u, std::thread::hardware_concurrency());
    o.say = [](const std::string& line) { std::printf("%s\n", line.c_str()); std::fflush(stdout); };
    bool dry = false;
    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        if (name == "--help" || name == "-h") { std::printf("%s", kUsage); return 0; }
        if (name == "--dry-run") { dry = true; continue; }
        if (i + 1 == argc) throw std::runtime_error(name + ": bilinmeyen secenek veya eksik deger");
        const std::string value = argv[++i];
        if (name == "--out") s.out = value;
        else if (name == "--clips") s.clips = whole("--clips", value);
        else if (name == "--seed") s.seed = whole("--seed", value);
        else if (name == "--threads") o.threads = (int) std::min<std::uint64_t>(whole("--threads", value), 1024);
        else if (name == "--wav") o.wavs = whole("--wav", value);
        else if (name == "--channels") {
            if (value != "mono" && value != "stereo") throw std::runtime_error("--channels: mono veya stereo");
            s.channels = value == "mono" ? 1 : 2;
        } else if (name == "--character") {
            int found = -1;
            for (int c = 0; c < kNumCharacters; ++c) if (value == kCharacters[c].id) found = c;
            if (found < 0) throw std::runtime_error("--character: bilinmeyen karakter: " + value);
            s.character = (Character) found;
        } else throw std::runtime_error("bilinmeyen secenek: " + name);
    }
    if (s.out.empty() || s.clips == 0) { std::fprintf(stderr, "%s", kUsage); return 2; }
    const auto room = space(s, o);
    std::printf("%llu klip, %d kanal, %d thread, gereken %.2f GB, bos %.2f GB\n", (unsigned long long) s.clips, s.channels, o.threads, (double) room.needed / 1e9, (double) room.available / 1e9);
    if (!dry) generate(s, o);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "HATA: %s\n", e.what());
    return 1;
}
