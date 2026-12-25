#pragma once
#include "Analysis.h"
#include "Decimator.h"
#include "Voice.h"
#include <memory>

// Plays a single voice without voice management or effects.
struct VoiceRig {
    struct Output { analysis::Signal left, right; };

    explicit VoiceRig(double sr = 44100) : rate(sr), voice(std::make_unique<ssv4::Voice>()), shared(std::make_unique<ssv4::VoiceContext>()) {
        shared->prepare(sr);
        voice->prepare(sr);
        decimator.prepare();
    }
    void set(ssv4::ParamId id, float value) { patch.set(id, value); }

    Output play(int note, double hold, double total, float velocity = 1.0f) {
        constexpr int base = ssv4::kControlTick / ssv4::kOversampling;
        Output out;
        out.left.resize((size_t) (total * rate) / base * base);
        out.right.resize(out.left.size());
        patch.snap();
        decimator.reset();
        voice->start(note, velocity, 1, 0);
        lastSound = 0;
        for (size_t pos = 0; pos < out.left.size(); pos += base) {
            float l[ssv4::kControlTick] = {}, r[ssv4::kControlTick] = {};
            if ((double) pos >= hold * rate) voice->release();
            if (voice->active()) {
                voice->render(l, r, ssv4::kControlTick, patch.values(), *shared);
                lastSound = (double) pos;
            }
            decimator.process(l, r, &out.left[pos], &out.right[pos], base);
        }
        return out;
    }

    double rate, lastSound = 0;
    ssv4::PatchState patch;
    std::unique_ptr<ssv4::Voice> voice;
    std::unique_ptr<ssv4::VoiceContext> shared;
    ssv4::Decimator decimator;
};
