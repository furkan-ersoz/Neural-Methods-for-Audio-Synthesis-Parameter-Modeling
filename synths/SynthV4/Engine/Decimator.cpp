#include "Decimator.h"
#include <cmath>

namespace ssv4 {

namespace {

double besselI0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; }
    return sum;
}

} // namespace

void Decimator::prepare() {
    // Passband to 0.444, stopband from 0.5 of the host rate, about 85 dB (Kaiser window).
    constexpr double pi = 3.14159265358979323846, beta = 8.3, cutoff = 0.4725 / kOversampling;
    const double middle = (kTaps - 1) / 2.0;
    double sum = 0;
    std::array<double, kTaps> h{};
    for (size_t i = 0; i < h.size(); ++i) {
        const double x = (double) i - middle, r = x / middle;
        const double sinc = x == 0.0 ? 2.0 * cutoff : std::sin(2.0 * pi * cutoff * x) / (pi * x);
        h[i] = sinc * besselI0(beta * std::sqrt(1.0 - r * r)) / besselI0(beta);
        sum += h[i];
    }
    for (size_t i = 0; i < h.size(); ++i) taps_[i] = (float) (h[i] / sum);
    reset();
}

void Decimator::reset() noexcept {
    left_.fill(0.0f);
    right_.fill(0.0f);
    position_ = 0;
}

void Decimator::process(const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numOutput) noexcept {
    constexpr int lanes = 8;
    for (int o = 0; o < numOutput; ++o) {
        for (int k = 0; k < kOversampling; ++k) {
            const auto p = (size_t) position_;
            left_[p] = left_[p + kTaps] = *inLeft++;
            right_[p] = right_[p + kTaps] = *inRight++;
            // The output is taken right after the first of each group so that an impulse at 0 lands exactly on kLatency.
            position_ = position_ + 1 == kTaps ? 0 : position_ + 1;
            if (k != 0) continue;
            const float* l = left_.data() + position_;
            const float* r = right_.data() + position_;
            float sl[lanes] = {}, sr[lanes] = {};
            int i = 0;
            for (; i + lanes <= kTaps; i += lanes)
                for (int j = 0; j < lanes; ++j) {
                    sl[j] += l[i + j] * taps_[(size_t) (i + j)];
                    sr[j] += r[i + j] * taps_[(size_t) (i + j)];
                }
            for (; i < kTaps; ++i) {
                sl[0] += l[i] * taps_[(size_t) i];
                sr[0] += r[i] * taps_[(size_t) i];
            }
            float a = 0, b = 0;
            for (int j = 0; j < lanes; ++j) { a += sl[j]; b += sr[j]; }
            *outLeft++ = a;
            *outRight++ = b;
        }
    }
}

} // namespace ssv4
