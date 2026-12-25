#include "WavetableBank.h"
#include <algorithm>
#include <cmath>

namespace ssv4 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxH = WavetableBank::kMaxHarmonics;

// Partial n contributes sine[n] * sin(n*phi) + cosine[n] * cos(n*phi).
struct Frame {
    std::array<double, kMaxH + 1> sine{}, cosine{};
    void add(int n, double amplitude, double phase = 0.0) {
        if (n < 1 || n > kMaxH) return;
        sine[(size_t) n] += amplitude * std::cos(phase);
        cosine[(size_t) n] += amplitude * std::sin(phase);
    }
};

double mix(double a, double b, double t) { return a + (b - a) * t; }
double ramp(double x, double from, double to) { return std::clamp((x - from) / (to - from), 0.0, 1.0); }

// Spreads partials in time so dense spectra do not pile up into one tall spike.
double schroeder(int n, int count) { return -kPi * n * (n - 1) / count; }

void basic(Frame& f, double p) {
    const double toSaw = ramp(p, 0.0, 0.49), toSquare = ramp(p, 0.51, 1.0);
    for (int n = 1; n <= kMaxH; ++n) {
        const double sine = n == 1 ? 1.0 : 0.0, saw = 1.0 / n, square = n % 2 ? 1.0 / n : 0.0;
        f.add(n, mix(mix(sine, saw, toSaw), square, toSquare));
    }
}

void pwm(Frame& f, double p) {
    const double width = mix(0.5, 0.05, p);
    for (int n = 1; n <= kMaxH; ++n) {
        const double a = 2.0 * kPi * n * width;
        f.cosine[(size_t) n] = std::sin(a) / n;
        f.sine[(size_t) n] = (1.0 - std::cos(a)) / n;
    }
}

void harmonic(Frame& f, double p) {
    const double count = 1.0 + 31.0 * p;
    for (int n = 1; n <= 32; ++n)
        f.add(n, std::clamp(count - n + 1.0, 0.0, 1.0) / std::sqrt((double) n), schroeder(n, 32));
}

void formant(Frame& f, double p) {
    const double centre = 2.0 * std::pow(12.0, p), width = 0.8 + 0.12 * centre;
    for (int n = 1; n <= kMaxH; ++n) {
        const double x = (n - centre) / width;
        f.add(n, 0.3 / n + std::exp(-0.5 * x * x), schroeder(n, 64));
    }
}

void organ(Frame& f, double p) {
    constexpr int partials[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 16};
    constexpr double registrations[4][10] = {
        {1.0, 0.15, 0.05, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00},
        {1.0, 0.70, 0.55, 0.20, 0.00, 0.10, 0.05, 0.00, 0.00, 0.00},
        {0.9, 0.80, 0.60, 0.70, 0.25, 0.45, 0.50, 0.10, 0.20, 0.10},
        {0.8, 0.90, 0.75, 0.90, 0.60, 0.80, 0.85, 0.60, 0.70, 0.65}};
    const double x = p * 3.0;
    const int i = std::min((int) x, 2);
    for (int k = 0; k < 10; ++k) f.add(partials[k], mix(registrations[i][k], registrations[i + 1][k], x - i), k * 1.9);
}

void digital(Frame& f, double p, const Fft& fft) {
    constexpr int size = Fft::kMaxSize;
    const double steps = std::round(64.0 * std::pow(5.0 / 64.0, p)), levels = 24.0 * std::pow(2.5 / 24.0, p);
    std::vector<float> x((size_t) size);
    std::vector<Complex> s((size_t) size / 2 + 1);
    for (int i = 0; i < size; ++i) {
        const double held = (std::floor((i + 0.5) * steps / size) + 0.5) / steps;
        x[(size_t) i] = (float) (std::round(std::sin(2.0 * kPi * held) * levels) / levels);
    }
    fft.forward(x.data(), s.data(), size);
    for (int n = 1; n <= kMaxH; ++n) {
        f.cosine[(size_t) n] = s[(size_t) n].re;
        f.sine[(size_t) n] = -s[(size_t) n].im;
    }
}

void vocal(Frame& f, double p) {
    // First three formants in Hz, placed as if the note were 130 Hz so the vowel follows the keyboard.
    constexpr double vowels[5][3] = {{800, 1150, 2900}, {400, 2000, 2800}, {280, 2300, 3000}, {450, 800, 2830}, {325, 700, 2700}};
    constexpr double gains[3] = {1.0, 0.6, 0.3}, widths[3] = {90, 130, 200};
    const double x = p * 4.0;
    const int i = std::min((int) x, 3);
    for (int n = 1; n <= kMaxH; ++n) {
        double a = 0.08 / n;
        for (int k = 0; k < 3; ++k) {
            const double d = (n * 130.0 - mix(vowels[i][k], vowels[i + 1][k], x - i)) / widths[k];
            a += gains[k] / (1.0 + d * d);
        }
        f.add(n, a / std::sqrt((double) n), schroeder(n, 48));
    }
}

void metallic(Frame& f, double p) {
    f.add(1, 0.6);
    int index = 0;
    for (int n = 7; n < 128; n += 2) {
        bool prime = true;
        for (int d = 3; d * d <= n; d += 2) prime = prime && n % d != 0;
        if (!prime) continue;
        const double present = std::clamp(3.0 + 25.0 * p - index, 0.0, 1.0);
        f.add(n, present * std::pow(7.0 / n, 0.35), 2.399963 * index * index);
        ++index;
    }
}

} // namespace

const WavetableBank& WavetableBank::shared() {
    static const WavetableBank bank;
    return bank;
}

WavetableBank::WavetableBank() {
    for (int level = 0; level < kLevels; ++level) {
        offsets_[(size_t) level] = frameSize_;
        frameSize_ += (size_t) size(level);
    }
    data_.resize(frameSize_ * kTables * kFrames);

    std::vector<Complex> spectrum(kMaxSize / 2 + 1);
    for (int t = 0; t < kTables; ++t)
        for (int i = 0; i < kFrames; ++i) {
            Frame f;
            const double p = (double) i / (kFrames - 1);
            switch ((Table) t) {
                case Table::basic: basic(f, p); break;
                case Table::pwm: pwm(f, p); break;
                case Table::harmonic: harmonic(f, p); break;
                case Table::formant: formant(f, p); break;
                case Table::organ: organ(f, p); break;
                case Table::digital: digital(f, p, fft_); break;
                case Table::vocal: vocal(f, p); break;
                case Table::metallic: metallic(f, p); break;
            }
            double energy = 0;
            for (size_t n = 1; n <= (size_t) kMaxH; ++n) energy += 0.5 * (f.sine[n] * f.sine[n] + f.cosine[n] * f.cosine[n]);
            const double gain = kRms / std::sqrt(energy);

            for (int level = 0; level < kLevels; ++level) {
                const int n = size(level);
                std::fill(spectrum.begin(), spectrum.end(), Complex{0, 0});
                for (int h = 1; h <= std::min(harmonics(level), n / 2 - 1); ++h)
                    spectrum[(size_t) h] = {(float) (0.5 * n * gain * f.cosine[(size_t) h]), (float) (-0.5 * n * gain * f.sine[(size_t) h])};
                fft_.inverse(spectrum.data(), data_.data() + ((size_t) t * kFrames + (size_t) i) * frameSize_ + offsets_[(size_t) level], n);
            }
        }
}

} // namespace ssv4
