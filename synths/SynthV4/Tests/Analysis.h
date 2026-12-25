#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>
#include <vector>

// Double-precision measurement code, deliberately independent of the engine's own FFT.
namespace analysis {

using Signal = std::vector<float>;
constexpr double kPi = 3.14159265358979323846;

inline double db(double amplitudeRatio) { return 20.0 * std::log10(amplitudeRatio + 1e-15); }
inline double dbPower(double powerRatio) { return 10.0 * std::log10(powerRatio + 1e-30); }
inline double noteHz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

inline double rms(const Signal& x, size_t from = 0, size_t to = ~size_t(0)) {
    to = std::min(to, x.size());
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i];
    return to > from ? std::sqrt(s / (double) (to - from)) : 0.0;
}
inline double mean(const Signal& x, size_t from = 0) {
    double s = 0;
    for (size_t i = from; i < x.size(); ++i) s += x[i];
    return s / (double) (x.size() - from);
}
// Level without any constant offset, which is inaudible and must not count as loudness.
inline double acRms(const Signal& x, size_t from = 0) {
    const double r = rms(x, from), m = mean(x, from);
    return std::sqrt(std::max(0.0, r * r - m * m));
}
inline double peak(const Signal& x) {
    double p = 0;
    for (float v : x) p = std::max(p, (double) std::abs(v));
    return p;
}

inline void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        std::vector<std::complex<double>> w(len / 2);
        for (size_t k = 0; k < len / 2; ++k) w[k] = std::polar(1.0, -2.0 * kPi * (double) k / (double) len);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w[k];
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

// Power spectrum of the last n samples with a 4-term Blackman-Harris window (sidelobes below -92 dB).
inline std::vector<double> power(const Signal& x, size_t n) {
    if (x.size() < n) throw std::runtime_error("analysis window is longer than the signal");
    std::vector<std::complex<double>> a(n);
    const size_t offset = x.size() - n;
    for (size_t i = 0; i < n; ++i) {
        const double t = 2.0 * kPi * (double) i / (double) n;
        a[i] = x[offset + i] * (0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t));
    }
    fft(a);
    std::vector<double> p(n / 2 + 1);
    for (size_t k = 0; k <= n / 2; ++k) p[k] = std::norm(a[k]);
    return p;
}

struct Harmonics {
    std::vector<double> energy; // energy[n] = n-th harmonic, energy[0] unused
    double total = 0, inharmonic = 0;
    double inharmonicDb() const { return dbPower(inharmonic / (total + 1e-30)); }
    double levelDb(size_t n) const { return dbPower(energy[n] / energy[1]); }
};

inline Harmonics harmonics(const Signal& x, double sampleRate, double f0, size_t n = 1 << 16) {
    const auto p = power(x, n);
    const double bin = sampleRate / (double) n;
    Harmonics h;
    h.energy.assign((size_t) (sampleRate / 2 / f0) + 1, 0.0);
    for (size_t k = 0; k < p.size(); ++k) {
        h.total += p[k];
        const double f = (double) k * bin;
        const auto nearest = (size_t) std::lround(f / f0);
        if (nearest >= 1 && std::abs(f - (double) nearest * f0) <= 5.0 * bin) {
            if (nearest < h.energy.size()) h.energy[nearest] += p[k];
        } else {
            h.inharmonic += p[k];
        }
    }
    return h;
}

inline double peakFrequency(const Signal& x, double sampleRate, double near, size_t n = 1 << 16) {
    const auto p = power(x, n);
    const double bin = sampleRate / (double) n;
    const auto centre = (size_t) std::lround(near / bin);
    size_t best = std::max<size_t>(centre, 21) - 20;
    for (size_t k = best; k < std::min(centre + 20, p.size() - 1); ++k) if (p[k] > p[best]) best = k;
    const double a = std::log(p[best - 1]), b = std::log(p[best]), c = std::log(p[best + 1]);
    return ((double) best + 0.5 * (a - c) / (a - 2 * b + c)) * bin;
}

} // namespace analysis
