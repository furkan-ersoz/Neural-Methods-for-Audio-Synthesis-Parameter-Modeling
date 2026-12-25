#include "Noise.h"
#include "Oscillator.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace ssv4 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kWhiteRms = 0.5; // at the host rate, matching the oscillators

// Power response of the BS.1770 loudness weighting (published 48 kHz coefficients).
double loudnessWeight(double hz) {
    const auto z = std::polar(1.0, -2.0 * kPi * std::min(hz, 23900.0) / 48000.0);
    const auto shelf = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z * z) / (1.0 - 1.69065929318241 * z + 0.73248077421585 * z * z);
    const auto highPass = (1.0 - 2.0 * z + z * z) / (1.0 - 1.99004745483398 * z + 0.99007225036621 * z * z);
    return std::norm(shelf * highPass);
}

} // namespace

void NoiseColors::prepare(double sampleRate) {
    const double rate = sampleRate * kOversampling, top = std::min(20000.0, sampleRate * 0.45);
    const auto energy = [&](double lp, double hp) {
        double sum = 0;
        for (double hz = 10; hz < top; hz += 10) {
            const auto z = std::polar(1.0, -2.0 * kPi * hz / rate);
            const auto low = lp / (1.0 - (1.0 - lp) * z), high = 1.0 - hp / (1.0 - (1.0 - hp) * z);
            sum += std::norm(low * high) * loudnessWeight(hz);
        }
        return sum;
    };
    const double reference = energy(1.0, 0.0);
    // Uniform noise in -1..1 has RMS 1/sqrt(3); decimation keeps 1/kOversampling of its power.
    const double white = kWhiteRms * std::sqrt(3.0 * kOversampling);
    for (int i = 0; i < kPoints; ++i) {
        const double tilt = 2.0 * i / (kPoints - 1) - 1.0;
        const double lowHz = 60000.0 * std::pow(120.0 / 60000.0, std::max(0.0, -tilt)), highHz = 60.0 * std::pow(10000.0 / 60.0, std::max(0.0, tilt));
        const double lp = tilt < 0 ? 1.0 - std::exp(-2.0 * kPi * lowHz / rate) : 1.0;
        const double hp = tilt > 0 ? 1.0 - std::exp(-2.0 * kPi * highHz / rate) : 0.0;
        points_[(size_t) i] = {(float) lp, (float) hp, (float) (white * std::sqrt(reference / energy(lp, hp)))};
    }
}

NoiseCoefficients NoiseColors::at(float color) const noexcept {
    const float x = std::clamp(color, 0.0f, 1.0f) * (float) (kPoints - 1);
    const auto i = (size_t) std::min((int) x, kPoints - 2);
    const float t = x - (float) i;
    const auto &a = points_[i], &b = points_[i + 1];
    return {a.lowPass + t * (b.lowPass - a.lowPass), a.highPass + t * (b.highPass - a.highPass), a.gain + t * (b.gain - a.gain)};
}

void Noise::start(std::uint32_t seed) noexcept {
    for (size_t c = 0; c < channels_.size(); ++c) {
        // splitmix-style scrambling: neighbouring seeds must give unrelated noise
        std::uint32_t x = (seed * 2u + (std::uint32_t) c + 1u) * 0x9E3779B9u;
        x = (x ^ (x >> 16)) * 0x85EBCA6Bu;
        x = (x ^ (x >> 13)) * 0xC2B2AE35u;
        channels_[c] = {(x ^ (x >> 16)) | 1u, 0.0f, 0.0f};
    }
}

void Noise::render(float* left, float* right, int n, const NoiseCoefficients& k) noexcept {
    float* out[] = {left, right};
    for (size_t c = 0; c < channels_.size(); ++c) {
        Channel s = channels_[c];
        for (int i = 0; i < n; ++i) {
            s.state ^= s.state << 13;
            s.state ^= s.state >> 17;
            s.state ^= s.state << 5;
            const float white = (float) (std::int32_t) s.state * (1.0f / 2147483648.0f);
            s.low += k.lowPass * (white - s.low);
            s.high += k.highPass * (s.low - s.high);
            out[c][i] = k.gain * (s.low - s.high);
        }
        channels_[c] = s;
    }
}

} // namespace ssv4
