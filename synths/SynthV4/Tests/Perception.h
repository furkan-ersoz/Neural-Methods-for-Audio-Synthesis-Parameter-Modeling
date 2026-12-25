#pragma once
#include "Analysis.h"
#include <algorithm>
#include <array>

namespace analysis {

// Loudest 400 ms of a sound by ITU-R BS.1770, in LUFS.
inline double loudest(const Signal& l, const Signal& r, double sr) {
    struct Biquad { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    const auto shelf = [sr] {
        const double k = std::tan(kPi * 1681.974450955533 / sr), q = 0.7071752369554196, vh = std::pow(10, 3.999843853973347 / 20), vb = std::pow(vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
        return Biquad{(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0};
    };
    const auto high = [sr] {
        const double k = std::tan(kPi * 38.13547087602444 / sr), q = 0.5003270373238773, a0 = 1 + k / q + k * k;
        return Biquad{1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0};
    };
    std::vector<double> sum(l.size() + 1);
    std::array<Biquad, 4> f{shelf(), high(), shelf(), high()};
    for (size_t i = 0; i < l.size(); ++i) {
        const double a = f[1].run(f[0].run(l[i])), b = f[3].run(f[2].run(r[i]));
        sum[i + 1] = sum[i] + a * a + b * b;
    }
    const auto window = (size_t) (0.4 * sr);
    double top = 0;
    for (size_t i = 0; i + window < sum.size(); i += window / 8) top = std::max(top, (sum[i + window] - sum[i]) / (double) window);
    return -0.691 + 10 * std::log10(top + 1e-20);
}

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
