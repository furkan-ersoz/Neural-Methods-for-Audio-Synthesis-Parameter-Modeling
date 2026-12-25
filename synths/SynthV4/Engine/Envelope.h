#pragma once

namespace ssv4 {

struct EnvelopeSettings { float attackMs = 2, decayMs = 300, sustain = 0.7f, releaseMs = 150; };

// Attack is the time to full level; decay and release are the time to fall by 60 dB. A sub-millisecond smoother rounds
// the corners between the stages, which would otherwise be heard as ticks on low notes.
class Envelope {
public:
    enum class Stage { idle, attack, decay, release };

    void prepare(double sampleRate) noexcept;
    void start() noexcept;
    void release() noexcept { if (stage_ != Stage::idle) stage_ = Stage::release; }
    void control(const EnvelopeSettings&) noexcept;
    void render(float* out, int n) noexcept;
    float advance(int n) noexcept; // same as render, returning only the last value
    bool active() const noexcept { return stage_ != Stage::idle; }
    Stage stage() const noexcept { return stage_; }
    float value() const noexcept { return smooth2_; }

private:
    float next() noexcept;

    Stage stage_ = Stage::idle;
    float level_ = 0, smooth1_ = 0, smooth2_ = 0;
    float rate_ = 88200, smoothing_ = 0.03f;
    EnvelopeSettings settings_{-1, -1, 0, -1};
    float attack_ = 0, decay_ = 0, release_ = 0;
};

} // namespace ssv4
