#include "TargetAudio.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

namespace {

// Silence at the start is cut only when it is too long to be a slow attack: of 1000 training clips none stays below
// -80 dB for 100 ms or below -60 dB for 200 ms.
struct Silence { double db, seconds; };
constexpr Silence kSilences[] = {{-80, 0.1}, {-60, 0.2}};

size_t firstAbove(const std::vector<float>& x, double level) {
    return (size_t) (std::find_if(x.begin(), x.end(), [&](float v) { return std::abs((double) v) >= level; }) - x.begin());
}

// Windowed sinc; also removes what the lower rate cannot hold.
std::vector<float> resample(const float* x, size_t n, double rate, double target, size_t wanted) {
    constexpr double pi = 3.14159265358979323846, zeros = 32;
    const double cut = std::min(1.0, target / rate) * 0.96, reach = zeros / cut;
    std::vector<float> y(wanted);
    for (size_t i = 0; i < wanted; ++i) {
        const double at = (double) i * rate / target;
        const auto from = (long) std::max(0.0, std::ceil(at - reach)), to = (long) std::min((double) n - 1, std::floor(at + reach));
        double sum = 0;
        for (long k = from; k <= to; ++k) {
            const double t = at - (double) k, u = pi * cut * t, w = pi * t / reach;
            sum += (double) x[k] * cut * (std::abs(u) < 1e-9 ? 1.0 : std::sin(u) / u) * (0.42 + 0.5 * std::cos(w) + 0.08 * std::cos(2 * w));
        }
        y[i] = (float) sum;
    }
    return y;
}

float peakOf(const std::vector<float>& x) {
    float top = 0;
    for (float v : x) top = std::max(top, std::abs(v));
    return top;
}

} // namespace

PreparedTarget prepareTarget(const std::vector<float>& mono, double rate, double modelRate, int samples, double peakDb) {
    constexpr float silent = 1e-4f; // -80 dBFS
    PreparedTarget out;
    const double top = (double) peakOf(mono);
    if (!(top > (double) silent)) return out;
    size_t start = 0;
    for (const auto& s : kSilences)
        if (const auto at = firstAbove(mono, top * std::pow(10.0, s.db / 20)); (double) at >= s.seconds * rate) start = std::max(start, at);
    out.skipped = (double) start / rate;

    const auto wanted = (size_t) samples, left = mono.size() - start;
    if (std::abs(rate - modelRate) < 1e-6) {
        out.sound.assign(mono.begin() + (std::ptrdiff_t) start, mono.begin() + (std::ptrdiff_t) (start + std::min(left, wanted)));
        out.sound.resize(wanted);
    } else {
        out.sound = resample(mono.data() + start, left, rate, modelRate, wanted);
    }
    const float peak = peakOf(out.sound);
    if (!(peak > silent)) return {};
    const double goal = std::pow(10.0, peakDb / 20);
    if (std::abs((double) peak - goal) > 1.0 / 32768) // otherwise it is there already, as exactly as 16 bits can be
        for (auto& v : out.sound) v = (float) ((double) v * goal / (double) peak);
    return out;
}

} // namespace ssv4
