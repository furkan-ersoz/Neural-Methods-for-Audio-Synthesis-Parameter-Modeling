#pragma once
#include <vector>

namespace ssv4 {

// Up to 50% mix the dry signal stays untouched while the wet one comes up; above that the dry one fades out.
struct MixGains {
    explicit MixGains(float mix) : dry(mix < 0.5f ? 1.0f : 2.0f - 2.0f * mix), wet(mix < 0.5f ? 2.0f * mix : 1.0f) {}
    float dry, wet;
};

// Stereo echo. A new time fades over from the old tap instead of sliding, so the pitch never bends.
class Delay {
public:
    static constexpr float kMaxMs = 2000.0f;

    void prepare(double sampleRate);
    void reset() noexcept;
    void process(float* left, float* right, int n, float timeMs, float feedback, float mix) noexcept;
    float wetPeak() const noexcept { return wetPeak_; }

private:
    struct Channel { std::vector<float> line; float low = 0.0f, high = 0.0f; };
    Channel channels_[2];
    float rate_ = 44100.0f, lowEase_ = 0.6f, highEase_ = 0.01f, fadeStep_ = 0.001f;
    int write_ = 0, tap_ = 0, nextTap_ = 0;
    float fade_ = 1.0f, mix_ = 0.0f, wetPeak_ = 0.0f;
    bool started_ = false;
};

} // namespace ssv4
