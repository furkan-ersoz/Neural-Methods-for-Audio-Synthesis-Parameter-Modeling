#pragma once
#include "Params.gen.h"
#include <array>
#include <string>

namespace ssv4 {

// What the patch model is doing right now; PatchMatch writes it and the interface only draws it. Message thread only.
class NeuralFlow {
public:
    enum class Status { noModel, idle, listening, deciding, playing, done };
    using Confidence = std::array<float, kNumPatchParams>;

    void setNoModel(std::string reason) { reason_ = std::move(reason); set(Status::noModel); }
    void reset() { set(Status::idle); }
    void begin() { set(Status::listening); }
    void setStep(int step, int of) { set(Status::deciding, step, of); }
    void setPlaying(int candidates) { set(Status::playing, 0, candidates); }
    void finish(const Confidence& c) { set(Status::done); confidence_ = c; }

    Status status() const noexcept { return status_; }
    bool running() const noexcept { return status_ == Status::listening || status_ == Status::deciding || status_ == Status::playing; }
    const std::string& reason() const noexcept { return reason_; } // of noModel
    int step() const noexcept { return step_; }
    int count() const noexcept { return count_; } // steps, or candidates while playing
    float confidence(ParamId id) const noexcept { return (int) id < kNumPatchParams ? confidence_[(std::size_t) id] : -1.0f; } // -1: not decided
    int version() const noexcept { return version_; }

private:
    void set(Status s, int step = 0, int count = 0) {
        status_ = s;
        step_ = step;
        count_ = count;
        confidence_.fill(-1.0f);
        ++version_;
    }
    Confidence confidence_ = [] { Confidence a{}; a.fill(-1.0f); return a; }();
    std::string reason_ = "Model not found";
    Status status_ = Status::noModel;
    int step_ = 0, count_ = 0, version_ = 0;
};

} // namespace ssv4
