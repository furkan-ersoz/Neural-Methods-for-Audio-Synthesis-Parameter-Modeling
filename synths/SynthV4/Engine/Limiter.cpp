#include "Limiter.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

void Limiter::prepare(double sampleRate) {
    window_ = latencyFor(sampleRate) + 1;
    for (auto* v : {&left_, &right_, &held_, &eased_}) v->assign((size_t) window_, 0.0f);
    release_ = 1.0f - std::exp(-1.0f / (0.08f * (float) sampleRate));
    reset();
}

void Limiter::reset() noexcept {
    for (auto* v : {&left_, &right_}) std::fill(v->begin(), v->end(), 0.0f);
    for (auto* v : {&held_, &eased_}) std::fill(v->begin(), v->end(), 1.0f);
    at_ = 0;
    state_ = gain_ = 1.0f;
    calm_ = 1 << 30;
}

// The needed gain is held for the look-ahead window, released slowly, then averaged over the same window. Each averaged
// value is at most what the leaving sample needs, so the ceiling is a hard guarantee.
void Limiter::process(float* left, float* right, int n) noexcept {
    for (int i = 0; i < n; ++i) {
        const float top = std::max(std::abs(left[i]), std::abs(right[i]));
        const float need = top > kCeiling ? kCeiling / top : 1.0f;
        const auto at = (size_t) at_;
        held_[at] = need;
        if (need < 1.0f) calm_ = 0;
        else if (calm_ < 1 << 30) ++calm_;

        const float low = calm_ < window_ ? *std::min_element(held_.begin(), held_.end()) : 1.0f;
        state_ = std::min(low, state_ + release_ * (1.0f - state_));
        if (state_ > 0.99999f && low >= 1.0f) state_ = 1.0f;
        eased_[at] = state_;

        gain_ = 1.0f;
        if (state_ < 1.0f || calm_ < 1 << 30) {
            float sum = 0.0f;
            bool open = true;
            for (float g : eased_) { sum += g; open = open && g >= 1.0f; }
            gain_ = open ? 1.0f : sum / (float) window_;
            if (open && calm_ >= window_) calm_ = 1 << 30;
        }

        left_[at] = left[i];
        right_[at] = right[i];
        if (++at_ == window_) at_ = 0;
        left[i] = std::clamp(left_[(size_t) at_] * gain_, -kCeiling, kCeiling);
        right[i] = std::clamp(right_[(size_t) at_] * gain_, -kCeiling, kCeiling);
    }
}

} // namespace ssv4
