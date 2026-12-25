#pragma once
#include "Voice.h"
#include <atomic>

namespace ssv4 {

// One writer, one reader, no locks: the reader always gets the newest complete block and the writer never waits.
template <class T> class TripleBuffer {
public:
    T& back() noexcept { return slots_[(size_t) back_]; }
    void publish() noexcept { back_ = middle_.exchange(back_ | kNew, std::memory_order_acq_rel) & 3; }
    bool fetch() noexcept {
        if ((middle_.load(std::memory_order_relaxed) & kNew) == 0) return false;
        front_ = middle_.exchange(front_, std::memory_order_acq_rel) & 3;
        return true;
    }
    const T& front() const noexcept { return slots_[(size_t) front_]; }

private:
    static constexpr int kNew = 4;
    std::array<T, 3> slots_{};
    std::atomic<int> middle_{1};
    int back_ = 0, front_ = 2;
};

struct UiState {
    static constexpr int kCycle = 256, kScope = 2048;

    bool playing = false; // a voice is sounding; when false only the meters and the scope are current
    int voices = 0;
    std::array<std::uint32_t, 4> held{};
    VoiceLive voice; // the newest note
    std::array<float, kCycle> waveA{}, waveB{};
    std::array<float, kScope> scope{}; // the last output samples, oldest first
    float voicePeak = 0, delayPeak = 0, reverbPeak = 0, outputPeak = 0, limiterGain = 1;

    bool holds(int note) const noexcept { return (held[(size_t) (note >> 5)] >> (note & 31) & 1u) != 0; }
};

} // namespace ssv4
