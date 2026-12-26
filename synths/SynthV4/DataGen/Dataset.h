#pragma once
#include "Clip.h"
#include <filesystem>
#include <functional>
#include <string>

namespace ssv4::datagen {

struct Settings {
    std::filesystem::path out;
    std::uint64_t clips = 0, seed = 1;
    int channels = 1;
    Character character = Character::dataGen;
    int clipsPerShard = 1000;
};

// These do not change the dataset, so they are not in the manifest.
struct RunOptions {
    int threads = 1;
    std::uint64_t wavs = 0;
    std::function<void(const std::string&)> say = [](const std::string&) {};
};

struct Space { std::uint64_t needed, available; };

std::string manifestText(const Settings&);
Space space(const Settings&, const RunOptions&); // needed: what is still missing
std::filesystem::path shardFile(const Settings&, const char* kind, std::uint64_t shard);
std::uint64_t numShards(const Settings&);
bool shardIsDone(const Settings&, std::uint64_t shard);

// Writes the missing shards. A shard gets its final name only when it is complete, so an interrupted run continues with
// the same call. Throws std::runtime_error before touching the disk if something does not fit.
void generate(const Settings&, const RunOptions&);

} // namespace ssv4::datagen
