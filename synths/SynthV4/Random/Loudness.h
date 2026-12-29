#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ssv4 {

// Loudest 400 ms of a sound by ITU-R BS.1770, in LUFS.
inline double loudest(const std::vector<float>& l, const std::vector<float>& r, double sr) {
    static constexpr double pi = 3.14159265358979323846;
    struct Biquad { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    const auto shelf = [sr] {
        const double k = std::tan(pi * 1681.974450955533 / sr), q = 0.7071752369554196, vh = std::pow(10, 3.999843853973347 / 20), vb = std::pow(vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
        return Biquad{(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0};
    };
    const auto high = [sr] {
        const double k = std::tan(pi * 38.13547087602444 / sr), q = 0.5003270373238773, a0 = 1 + k / q + k * k;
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

} // namespace ssv4
