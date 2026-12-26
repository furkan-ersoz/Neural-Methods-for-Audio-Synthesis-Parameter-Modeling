#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace ssv4 {

// Feedback delay network with eight lines. Each line's loss is computed from its length, so `decay` is the real RT60.
class Reverb {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void process(float* left, float* right, int n, float decaySeconds, float toneHz, float mix) noexcept;
    float wetPeak() const noexcept { return wetPeak_; }

private:
    static constexpr int kLines = 8, kDiffusers = 4;
    struct Diffuser {
        std::vector<float> line;
        int at = 0;
        float process(float x) noexcept {
            float& cell = line[(size_t) at];
            const float y = cell - 0.62f * x;
            cell = x + 0.62f * y;
            if (++at == (int) line.size()) at = 0;
            return y;
        }
    };
    struct Line { std::vector<float> data; float length = 0, gain = 0, low = 0, phase = 0, step = 0; };
    struct Tone { float a = 0, b = 0; }; // state-variable low-pass, 12 dB/oct

    std::array<std::array<Diffuser, kDiffusers>, 2> diffusers_;
    std::array<Line, kLines> lines_;
    std::array<Tone, 2> tones_;
    std::array<float, 2> rumble_{};
    float rate_ = 44100, damping_ = 0.8f, rumbleEase_ = 0.01f, depth_ = 5.0f;
    float decay_ = -1, tone_ = -1, g_ = 0, a1_ = 0, a2_ = 0, a3_ = 0, level_ = 0, levelGoal_ = 0;
    float mix_ = 0, wetPeak_ = 0;
    int write_ = 0;
    bool started_ = false;
};

} // namespace ssv4
