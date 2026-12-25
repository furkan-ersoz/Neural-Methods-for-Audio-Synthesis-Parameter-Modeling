#pragma once
#include <vector>

namespace ssv4 {

struct Complex { float re, im; };

// Real FFT for power-of-two sizes up to kMaxSize. Twiddles are built in the constructor; transforms never allocate.
class Fft {
public:
    static constexpr int kMaxSize = 4096;

    Fft();
    void forward(const float* x, Complex* spectrum, int size) const noexcept; // writes size/2 + 1 bins
    void inverse(Complex* spectrum, float* x, int size) const noexcept;       // destroys spectrum, inverse(forward(x)) == x

private:
    void transform(Complex* z, int size, bool inverse) const noexcept;
    std::vector<Complex> twiddles_;
};

} // namespace ssv4
