#pragma once
#include "Params.gen.h"
#include <cstddef>

namespace ssv4 {

inline constexpr const ParamInfo& info(ParamId id) { return kParams[(int) id]; }

// Values are always in the schema's unit; norm is the 0..1 knob position.
namespace ParamCodec {

float clamp(ParamId id, float value);
float toValue(ParamId id, float norm);
float toNorm(ParamId id, float value);
float toGain(ParamId id, float decibels);
void toText(ParamId id, float value, char* out, std::size_t size);
float fromText(ParamId id, const char* text);

} // namespace ParamCodec
} // namespace ssv4
