#!/usr/bin/env bash
# Derler, test eder, sonra verilen seçeneklerle üretimi başlatır:
#   synths/SynthV4/DataGen/runpod.sh --out /workspace/set100k --clips 100000 --seed 1
# Kesilirse aynı komut kaldığı yerden devam eder. TESTS=0 testleri atlar.
set -euo pipefail

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
build=${BUILD:-$HOME/ss-v4-datagen-build}
threads=${THREADS:-${RUNPOD_CPU_COUNT:-$(nproc)}}

if ! command -v cmake >/dev/null || ! command -v g++ >/dev/null || ! command -v git >/dev/null || ! python3 -c "import numpy, matplotlib" 2>/dev/null; then
    apt-get update
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends cmake make g++ git python3 python3-numpy python3-matplotlib
fi

cmake -S "$repo" -B "$build" -DCMAKE_BUILD_TYPE=Release -DSMARTSYNTH_BUILD_PLUGIN=OFF
cmake --build "$build" -j"$threads"
if [ "${TESTS:-1}" = 1 ]; then
    ctest --test-dir "$build" -j"$threads" --output-on-failure
fi
exec "$build/synths/SynthV4/SynthV4DataGen" --threads "$threads" "$@"
