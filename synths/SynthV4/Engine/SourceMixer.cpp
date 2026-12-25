#include "SourceMixer.h"
#include <algorithm>

namespace ssv4 {

void SourceMixer::prepare(double sampleRate, const WavetableBank& bank) {
    a_.prepare(sampleRate, bank);
    b_.prepare(sampleRate, bank);
    start(1, 0);
}

void SourceMixer::start(std::uint32_t seed, int staggerTicks) noexcept {
    a_.start(staggerTicks);
    b_.start(staggerTicks);
    noise_.start(seed);
    gainA_ = gainB_ = gainNoise_ = {};
    started_ = false;
}

void SourceMixer::control(const SourceSettings& s, CycleWorkspace& work) noexcept {
    gainA_.target = s.gainA;
    gainB_.target = s.gainB;
    gainNoise_.target = s.gainNoise;
    if (!started_) {
        gainA_.current = s.gainA;
        gainB_.current = s.gainB;
        gainNoise_.current = s.gainNoise;
        started_ = true;
    }
    noiseCoefficients_ = s.noise;
    fm_ = s.a.warp == WarpA::fm && gainA_.active();
    if (gainB_.active() || fm_) b_.control(s.b, work, fm_);
    if (gainA_.active()) a_.control(s.a, work, false, fm_ ? &b_ : nullptr);
}

void SourceMixer::add(float* left, float* right, const float* l, const float* r, int n, Gain& g) noexcept {
    const float step = (g.target - g.current) / (float) n;
    for (int i = 0; i < n; ++i) {
        const float gain = g.current + step * (float) (i + 1);
        left[i] += gain * l[i];
        right[i] += gain * r[i];
    }
    g.current = g.target;
}

void SourceMixer::render(float* left, float* right, int n) noexcept {
    std::fill_n(left, n, 0.0f);
    std::fill_n(right, n, 0.0f);
    std::array<float, kControlTick> l, r, fm;
    const auto clear = [&] { l.fill(0.0f); r.fill(0.0f); };

    if (gainA_.active()) {
        if (fm_) b_.renderModulator(fm.data(), n);
        clear();
        a_.render(l.data(), r.data(), n, fm_ ? fm.data() : nullptr);
        add(left, right, l.data(), r.data(), n, gainA_);
    }
    if (gainB_.active()) {
        clear();
        b_.render(l.data(), r.data(), n, nullptr);
        add(left, right, l.data(), r.data(), n, gainB_);
    } else if (fm_) {
        b_.skip(n);
    }
    if (gainNoise_.active()) {
        noise_.render(l.data(), r.data(), n, noiseCoefficients_);
        add(left, right, l.data(), r.data(), n, gainNoise_);
    }
}

} // namespace ssv4
