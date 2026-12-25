#pragma once
#include "Analysis.h"
#include "SynthEngine.h"
#include <algorithm>
#include <memory>

struct MidiEvent { double at; int status, data1, data2; };

struct EngineRig {
    struct Output { analysis::Signal left, right; };

    explicit EngineRig(double sr = 44100) : rate(sr), engine(std::make_unique<ssv4::SynthEngine>()) { engine->prepare(sr, 512); }

    void set(ssv4::ParamId id, float value) { engine->setParam(id, value); }

    // Events must be sorted by time. The output is shifted back by the reported latency.
    Output play(const std::vector<MidiEvent>& events, double seconds, int block = 512) {
        const int latency = engine->latencySamples(), total = (int) (seconds * rate) + latency;
        Output out;
        out.left.resize((size_t) total);
        out.right.resize((size_t) total);
        size_t next = 0;
        for (int start = 0; start < total; start += block) {
            const int end = std::min(total, start + block);
            int pos = start;
            while (next < events.size() && (int) std::lround(events[next].at * rate) < end) {
                const int at = std::max(pos, (int) std::lround(events[next].at * rate));
                engine->render(&out.left[(size_t) pos], &out.right[(size_t) pos], at - pos);
                pos = at;
                engine->midi((std::uint8_t) events[next].status, (std::uint8_t) events[next].data1, (std::uint8_t) events[next].data2);
                ++next;
            }
            engine->render(&out.left[(size_t) pos], &out.right[(size_t) pos], end - pos);
        }
        out.left.erase(out.left.begin(), out.left.begin() + latency);
        out.right.erase(out.right.begin(), out.right.begin() + latency);
        return out;
    }

    double rate;
    std::unique_ptr<ssv4::SynthEngine> engine;
};
