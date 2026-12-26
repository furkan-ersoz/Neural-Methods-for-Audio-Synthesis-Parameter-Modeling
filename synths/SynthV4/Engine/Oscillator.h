#pragma once
#include "WavetableBank.h"
#include <cstdint>

namespace ssv4 {

inline constexpr int kOversampling = 2;
inline constexpr int kControlTick = 32; // oversampled samples between control() calls

struct OscSettings {
    Table table = Table::basic;
    float position = 0.0f;    // 0..1
    WarpA warp = WarpA::off;  // oscillator B never receives fm
    float warpAmount = 0.0f;  // 0..1
    float frequency = 440.0f; // Hz, all pitch modulation included
    float unisonCents = 0.0f;
};

// One period of the final waveform, padded for 4-point interpolation.
struct Cycle {
    static constexpr int kPadding = 3;
    int size = 512;
    std::array<float, WavetableBank::kMaxSize + kPadding> data{};
    void wrap() noexcept;
    float read(std::uint32_t phase) const noexcept;
};

// Scratch memory for building cycles; one per engine is enough because voices are rendered one after another.
struct CycleWorkspace {
    Cycle source;
    std::array<float, WavetableBank::kMaxSize> shaped{};
    std::array<Complex, WavetableBank::kMaxSize / 2 + 1> spectrum{};
};

// Warps are applied to a whole period, which is then band-limited in the frequency domain and played back like any
// other wavetable. A period only contains exact harmonics, so shaping it cannot alias; changes cross-fade between periods.
class Oscillator {
public:
    static constexpr int kCopies = 7;

    void prepare(double sampleRate, const WavetableBank& bank);
    void reset() noexcept { player_.fade = modulator_.fade = 1.0f; } // drops a cross-fade the last note left unfinished
    // staggerTicks delays the first rebuild so that a chord's voices do not all rebuild in the same tick.
    void start(int staggerTicks = 0) noexcept;

    // Call before every kControlTick samples. An FM carrier needs its modulator, already controlled for this tick
    // but not yet advanced.
    void control(const OscSettings&, CycleWorkspace&, bool buildModulator, const Oscillator* modulator = nullptr) noexcept;

    // Adds n <= kControlTick oversampled samples. fm is the modulator signal or nullptr.
    void render(float* left, float* right, int n, const float* fm) noexcept;
    void renderModulator(float* out, int n) noexcept; // reads the centre copy without advancing it
    void copyCycle(float* out, int n) const noexcept; // the current period, resampled for displays
    void skip(int n) noexcept;                        // advances the phases of an inaudible oscillator

private:
    float modulatorSlopeHz() const noexcept { return modulatorSlope_ * frequency_; }
    struct Key {
        Table table = Table::basic;
        WarpA warp = WarpA::off;
        float position = -1.0f, amount = -1.0f, harmonics = 0.0f, audible = 0.0f; // partials kept, partials below 20 kHz
        bool matches(const Key&) const noexcept;
    };
    // Two periods and the cross-fade between them.
    struct Player {
        std::array<Cycle, 2> cycles;
        int current = 0;
        float fade = 1.0f; // weight of cycles[current]
        Cycle& next() noexcept { return cycles[(size_t) (1 - current)]; }
        void swap(bool immediately) noexcept { current = 1 - current; fade = immediately ? 1.0f : 0.0f; }
    };

    void build(const Key&, CycleWorkspace&, Cycle&) noexcept;
    void buildModulatorFrom(const Cycle&, CycleWorkspace&, Cycle&) noexcept;
    void updateUnison(float cents) noexcept;
    int levelFor(float harmonics) const noexcept;
    float fmMakeUp(const Oscillator& modulator) const noexcept;

    const WavetableBank* bank_ = nullptr;
    float oversampledRate_ = 88200.0f, bandLimit_ = 44100.0f, fadeStep_ = 1.0f / 256.0f;

    Key key_;
    Player player_, modulator_;
    bool started_ = false, modulatorValid_ = false;
    float modulatorSlope_ = 0.0f, modulatorLimit_ = 0.0f;

    float frequency_ = 440.0f, cents_ = -1.0f;
    float fmDepth_ = 0.0f, fmDepthTarget_ = 0.0f;
    float fmGain_ = 1.0f, fmGainTarget_ = 1.0f;
    int ticksToMakeUp_ = 0, ticksToRebuild_ = 0;
    float offsetLeft_ = 0.0f, offsetRight_ = 0.0f, offsetRate_ = 0.0f; // running mean of the FM output
    std::array<std::uint32_t, kCopies> phase_{}, increment_{};
    std::array<float, kCopies> ratio_{}, left_{}, right_{}, leftTarget_{}, rightTarget_{};
};

} // namespace ssv4
