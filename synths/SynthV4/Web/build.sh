#!/bin/bash
# Builds the engine for the browser: bash synths/SynthV4/Web/build.sh OUT_FOLDER (needs Emscripten and Python).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
out="$1"
mkdir -p "$out/generated"
python3 "$here/schema/generate_params.py" "$here/schema/synth_v4.json" "$out/generated/Params.gen.h"
python3 "$here/presets/make_presets.py" "$here/schema/synth_v4.json" "$here/presets/factory.json" "$out/generated/Presets.gen.h"
em++ -std=c++17 -O3 -flto -fno-exceptions -fno-rtti -Wall -Wextra -msimd128 \
    -sSTANDALONE_WASM --no-entry -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=33554432 \
    -I"$here/Engine" -I"$here/Random" -I"$out/generated" \
    "$here/Web/Browser.cpp" "$here"/Engine/*.cpp "$here/Random/Characters.cpp" -o "$out/synthv4.wasm"
