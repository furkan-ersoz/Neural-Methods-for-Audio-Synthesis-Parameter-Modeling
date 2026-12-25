#pragma once
#include "Params.gen.h"
#include <array>

namespace ssv4 {

// What the patch model reports while it reads a target sound. The interface only draws what is written here; until a V4
// model is trained nothing writes to it, and the status says so. Message thread only.
class NeuralFlow {
public:
    enum class Status { noModel, idle, listening, deciding, done };

    Status status() const noexcept { return status_; }
    void setStatus(Status s) noexcept { status_ = s; ++version_; }
    void begin() noexcept { confidence_.fill(-1.0f); setStatus(Status::listening); }
    void decide(ParamId id, float confidence) noexcept {
        if ((int) id >= kNumPatchParams) return;
        confidence_[(std::size_t) id] = confidence;
        setStatus(Status::deciding);
    }
    float confidence(ParamId id) const noexcept { return (int) id < kNumPatchParams ? confidence_[(std::size_t) id] : -1.0f; } // -1: not decided
    int version() const noexcept { return version_; }

private:
    std::array<float, kNumPatchParams> confidence_ = [] { std::array<float, kNumPatchParams> a{}; a.fill(-1.0f); return a; }();
    Status status_ = Status::noModel;
    int version_ = 0;
};

} // namespace ssv4
