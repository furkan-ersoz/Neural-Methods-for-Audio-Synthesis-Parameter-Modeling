#include "ParamCodec.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ssv4::ParamCodec {

float clamp(ParamId id, float value) {
    const auto& p = info(id);
    if (std::isnan(value)) return p.def;
    value = std::clamp(value, p.min, p.max);
    // nearbyint, not round: JUCE's stepped parameters break ties to even, and both must agree.
    return p.curve == Curve::integer || p.curve == Curve::choice ? std::nearbyint(value) : value;
}

float toValue(ParamId id, float norm) {
    const auto& p = info(id);
    if (std::isnan(norm)) return p.def;
    norm = std::clamp(norm, 0.0f, 1.0f);
    float v = p.min + (p.max - p.min) * norm;
    switch (p.curve) {
        case Curve::log: v = p.min * std::pow(p.max / p.min, norm); break;
        case Curve::square: v = p.min + (p.max - p.min) * norm * norm; break;
        case Curve::signedSquare: { const float x = 2.0f * norm - 1.0f; v = p.max * x * std::abs(x); break; }
        case Curve::linear: case Curve::integer: case Curve::choice: break;
    }
    return clamp(id, v);
}

float toNorm(ParamId id, float value) {
    const auto& p = info(id);
    value = clamp(id, value);
    const float x = (value - p.min) / (p.max - p.min);
    switch (p.curve) {
        case Curve::log: return std::clamp(std::log(value / p.min) / std::log(p.max / p.min), 0.0f, 1.0f);
        case Curve::square: return std::sqrt(x);
        case Curve::signedSquare: return 0.5f + 0.5f * std::copysign(std::sqrt(std::abs(value) / p.max), value);
        case Curve::linear: case Curve::integer: case Curve::choice: break;
    }
    return x;
}

float toGain(ParamId id, float decibels) {
    const auto& p = info(id);
    return p.offAtMin && decibels <= p.min ? 0.0f : std::pow(10.0f, decibels / 20.0f);
}

void toText(ParamId id, float v, char* out, std::size_t size) {
    const auto& p = info(id);
    if (p.curve == Curve::choice) { std::snprintf(out, size, "%s", p.choices[(int) clamp(id, v)]); return; }
    if (p.offAtMin && v <= p.min) { std::snprintf(out, size, "Off"); return; }

    const auto print = [&](float x, const char* unit) {
        const float a = std::abs(x);
        std::snprintf(out, size, "%.*f %s", a < 9.995f ? 2 : a < 99.95f ? 1 : 0, (double) x, unit);
    };
    const bool isSigned = p.min == -p.max;
    if (isSigned && std::abs(v) < 0.05f) v = 0.0f;
    switch (p.unit) {
        case Unit::hertz: v >= 999.5f ? print(v / 1000.0f, "kHz") : print(v, "Hz"); break;
        case Unit::milliseconds: v >= 999.5f ? print(v / 1000.0f, "s") : print(v, "ms"); break;
        case Unit::seconds: print(v, "s"); break;
        case Unit::decibels: std::snprintf(out, size, "%.1f dB", (double) v); break;
        case Unit::semitones: std::snprintf(out, size, isSigned && v != 0.0f ? "%+.0f st" : "%.0f st", (double) v); break;
        case Unit::cents: std::snprintf(out, size, isSigned && v != 0.0f ? "%+.1f ct" : "%.1f ct", (double) v); break;
        case Unit::percent: std::snprintf(out, size, isSigned && v != 0.0f ? "%+.1f %%" : "%.1f %%", (double) v); break;
        case Unit::none: std::snprintf(out, size, "%g", (double) v); break;
    }
}

float fromText(ParamId id, const char* text) {
    const auto& p = info(id);
    std::string s;
    for (const char* c = text; *c; ++c)
        if (!std::isspace((unsigned char) *c)) s += *c == ',' ? '.' : (char) std::tolower((unsigned char) *c);

    if (p.curve == Curve::choice) {
        for (int i = 0; i < p.numChoices; ++i) {
            std::string name;
            for (const char* c = p.choices[i]; *c; ++c) if (*c != ' ') name += (char) std::tolower((unsigned char) *c);
            if (name == s) return (float) i;
        }
        return p.def;
    }
    if (p.offAtMin && s == "off") return p.min;

    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    if (end == s.c_str()) return p.def;
    if (p.unit == Unit::hertz && *end == 'k') v *= 1000.0f;
    if (p.unit == Unit::milliseconds && *end == 's') v *= 1000.0f;
    if (p.unit == Unit::seconds && *end == 'm') v /= 1000.0f;
    return clamp(id, v);
}

} // namespace ssv4::ParamCodec
