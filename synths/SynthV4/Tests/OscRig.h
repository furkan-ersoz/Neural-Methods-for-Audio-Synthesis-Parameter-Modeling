#pragma once
#include "Analysis.h"
#include "Decimator.h"
#include "Oscillator.h"
#include <functional>
#include <memory>

// Runs oscillator A (optionally frequency-modulated by B) through the decimator, with no filter or envelope.
struct OscRig {
    using Settings = ssv4::OscSettings;
    struct Output { analysis::Signal left, right; };

    explicit OscRig(double sr) : sampleRate(sr), workspace(std::make_unique<ssv4::CycleWorkspace>()),
        a(std::make_unique<ssv4::Oscillator>()), b(std::make_unique<ssv4::Oscillator>()) {
        const auto& bank = ssv4::WavetableBank::shared();
        a->prepare(sr, bank);
        b->prepare(sr, bank);
        decimator.prepare();
    }

    // update(seconds, a, b) may change the settings before every control tick.
    Output render(Settings sa, Settings sb, int numSamples, const std::function<void(double, Settings&, Settings&)>& update = {}) {
        constexpr int tick = ssv4::kControlTick, base = tick / ssv4::kOversampling;
        Output out;
        out.left.resize((size_t) numSamples);
        out.right.resize((size_t) numSamples);
        a->start();
        b->start();
        decimator.reset();
        float l[tick], r[tick], fm[tick], ol[base], orr[base];
        for (int pos = 0; pos < numSamples; pos += base) {
            if (update) update(pos / sampleRate, sa, sb);
            const bool useFm = sa.warp == ssv4::WarpA::fm;
            std::fill_n(l, tick, 0.0f);
            std::fill_n(r, tick, 0.0f);
            if (useFm) {
                b->control(sb, *workspace, true);
                b->renderModulator(fm, tick);
            }
            a->control(sa, *workspace, false, useFm ? b.get() : nullptr);
            a->render(l, r, tick, useFm ? fm : nullptr);
            b->skip(tick);
            decimator.process(l, r, ol, orr, base);
            for (int i = 0; i < base && pos + i < numSamples; ++i) {
                out.left[(size_t) (pos + i)] = ol[i];
                out.right[(size_t) (pos + i)] = orr[i];
            }
        }
        return out;
    }

    static Settings settings(ssv4::Table table, float position, double hz, ssv4::WarpA warp = ssv4::WarpA::off, float amount = 0.0f) {
        Settings s;
        s.table = table;
        s.position = position;
        s.frequency = (float) hz;
        s.warp = warp;
        s.warpAmount = amount;
        return s;
    }

    double sampleRate;
    std::unique_ptr<ssv4::CycleWorkspace> workspace;
    std::unique_ptr<ssv4::Oscillator> a, b;
    ssv4::Decimator decimator;
};
