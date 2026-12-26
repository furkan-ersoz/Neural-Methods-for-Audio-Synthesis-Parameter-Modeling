#pragma once
#include "Analysis.h"
#include "Loudness.h"
#include <algorithm>
#include <array>

namespace analysis {

using ssv4::loudest;

constexpr size_t kMelBands = 64;
using MelImage = std::vector<std::array<float, kMelBands>>; // dB per frame and band, floored 70 dB below 0 dBFS

inline MelImage melImage(const Signal& x, double sr) {
    constexpr size_t n = 2048, hop = 512;
    const auto mel = [](double f) { return 2595 * std::log10(1 + f / 700); };
    const auto hz = [](double m) { return 700 * (std::pow(10, m / 2595) - 1); };
    std::array<double, kMelBands + 2> edge;
    for (size_t b = 0; b < edge.size(); ++b) edge[b] = hz(mel(30) + (mel(16000) - mel(30)) * (double) b / (kMelBands + 1));
    MelImage image;
    std::vector<std::complex<double>> a(n);
    for (size_t at = 0; at + n <= x.size(); at += hop) {
        for (size_t i = 0; i < n; ++i) a[i] = x[at + i] * (0.5 - 0.5 * std::cos(2 * kPi * (double) i / n));
        fft(a);
        std::array<float, kMelBands> row;
        for (size_t b = 0; b < kMelBands; ++b) {
            double e = 0;
            const double lo = std::min(edge[b], edge[b + 1] - sr / n), hi = std::max(edge[b + 2], edge[b + 1] + sr / n);
            for (size_t k = (size_t) (lo * n / sr) + 1; k < n / 2 && (double) k * sr / n < hi; ++k) {
                const double f = (double) k * sr / n;
                e += std::norm(a[k]) * (f < edge[b + 1] ? (f - lo) / (edge[b + 1] - lo) : (hi - f) / (hi - edge[b + 1]));
            }
            row[b] = (float) (10 * std::log10(e * 16.0 / ((double) n * n) + 1e-7));
        }
        image.push_back(row);
    }
    return image;
}

inline double melDistance(const MelImage& a, const MelImage& b) {
    const size_t frames = std::min(a.size(), b.size());
    double sum = 0;
    for (size_t t = 0; t < frames; ++t) for (size_t k = 0; k < kMelBands; ++k) sum += std::abs(a[t][k] - b[t][k]);
    return sum / (double) (frames * kMelBands);
}

// The same over the cells where at least one of the two sounds is audible, so shared silence does not count as likeness.
inline double audibleDistance(const MelImage& a, const MelImage& b) {
    double sum = 0;
    size_t cells = 0;
    for (size_t t = 0; t < std::min(a.size(), b.size()); ++t)
        for (size_t k = 0; k < kMelBands; ++k)
            if (std::max(a[t][k], b[t][k]) > -65) { sum += std::abs(a[t][k] - b[t][k]); ++cells; }
    return cells > 0 ? sum / (double) cells : 0;
}

} // namespace analysis
