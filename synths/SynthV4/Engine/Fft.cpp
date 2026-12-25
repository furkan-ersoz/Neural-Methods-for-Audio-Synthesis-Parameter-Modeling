#include "Fft.h"
#include <cmath>
#include <cstring>
#include <utility>

namespace ssv4 {

Fft::Fft() : twiddles_((size_t) kMaxSize / 2) {
    for (size_t k = 0; k < twiddles_.size(); ++k) {
        const double a = -2.0 * 3.14159265358979323846 * (double) k / kMaxSize;
        twiddles_[k] = {(float) std::cos(a), (float) std::sin(a)};
    }
}

void Fft::transform(Complex* z, int n, bool inverse) const noexcept {
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(z[i], z[j]);
    }
    for (int i = 0; i + 1 < n; i += 2) {
        const Complex u = z[i], v = z[i + 1];
        z[i] = {u.re + v.re, u.im + v.im};
        z[i + 1] = {u.re - v.re, u.im - v.im};
    }
    const float sign = inverse ? -1.0f : 1.0f;
    for (int length = 4; length <= n; length <<= 1) {
        const int half = length / 2, stride = kMaxSize / length;
        for (int i = 0; i < n; i += length) {
            Complex* a = z + i;
            Complex* b = a + half;
            for (int k = 0; k < half; ++k) {
                const Complex w = twiddles_[(size_t) (k * stride)];
                const float wi = w.im * sign;
                const float re = b[k].re * w.re - b[k].im * wi, im = b[k].re * wi + b[k].im * w.re;
                b[k] = {a[k].re - re, a[k].im - im};
                a[k] = {a[k].re + re, a[k].im + im};
            }
        }
    }
}

void Fft::forward(const float* x, Complex* s, int size) const noexcept {
    const int m = size / 2, stride = kMaxSize / size;
    for (int k = 0; k < m; ++k) s[k] = {x[2 * k], x[2 * k + 1]};
    transform(s, m, false);
    const Complex z0 = s[0];
    s[0] = {z0.re + z0.im, 0.0f};
    s[m] = {z0.re - z0.im, 0.0f};
    for (int k = 1; k <= m / 2; ++k) {
        const Complex a = s[k], b = s[m - k], w = twiddles_[(size_t) (k * stride)];
        const float er = 0.5f * (a.re + b.re), ei = 0.5f * (a.im - b.im);
        const float dr = 0.5f * (a.im + b.im), di = -0.5f * (a.re - b.re);
        const float tr = dr * w.re - di * w.im, ti = dr * w.im + di * w.re;
        s[k] = {er + tr, ei + ti};
        s[m - k] = {er - tr, ti - ei};
    }
}

void Fft::inverse(Complex* s, float* x, int size) const noexcept {
    const int m = size / 2, stride = kMaxSize / size;
    s[0] = {0.5f * (s[0].re + s[m].re), 0.5f * (s[0].re - s[m].re)};
    for (int k = 1; k <= m / 2; ++k) {
        const Complex a = s[k], b = s[m - k], w = twiddles_[(size_t) (k * stride)];
        const float er = 0.5f * (a.re + b.re), ei = 0.5f * (a.im - b.im);
        const float tr = 0.5f * (a.re - b.re), ti = 0.5f * (a.im + b.im);
        const float dr = tr * w.re + ti * w.im, di = ti * w.re - tr * w.im;
        s[k] = {er - di, ei + dr};
        s[m - k] = {er + di, dr - ei};
    }
    transform(s, m, true);
    const float scale = 1.0f / (float) m;
    for (int k = 0; k < m; ++k) {
        x[2 * k] = s[k].re * scale;
        x[2 * k + 1] = s[k].im * scale;
    }
}

} // namespace ssv4
