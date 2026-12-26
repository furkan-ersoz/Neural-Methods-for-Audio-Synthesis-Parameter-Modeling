#!/usr/bin/env bash
# RunPod'da eğitim hattı. Kesilirse aynı komut kaldığı yerden sürer; SSH kopsa da çalışma durmaz.
#   bash ml/runpod.sh all                      bütün adımlar
#   bash ml/runpod.sh setup|data|mel|benchmark|train|evaluate|export
#   MODEL=flow CLIPS=10000 bash ml/runpod.sh train batch=256 steps=20000     (sondakiler config ayarı)
# Ortam: WORK, MODEL, CLIPS, LIMIT, VAL, TEST, RUN, STOP_POD=1 (yalnızca all bitince pod'u durdurur)
set -euo pipefail

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-/workspace/ssv4}
MODEL=${MODEL:-flow}
CLIPS=${CLIPS:-10000}
LIMIT=${LIMIT:-$CLIPS}
VAL=${VAL:-1000}
TEST=${TEST:-1000}
run=$WORK/runs/${RUN:-$MODEL-$LIMIT}
sets=$WORK/data
train_set=$sets/train-$CLIPS val_set=$sets/val-$VAL test_set=$sets/test-$TEST
export SSV4_BUILD=$WORK/build BUILD=$WORK/build PIP_CACHE_DIR=$WORK/pip-cache PYTHONUNBUFFERED=1
python=$WORK/venv/bin/python

stage=${1:-}
case $stage in setup|data|mel|benchmark|train|evaluate|export|all) shift ;; *) sed -n '2,6p' "$0"; exit 2 ;; esac

die() { echo "HATA: $*" >&2; exit 1; }

if [ -z "${SSV4_DETACHED:-}" ]; then
    mkdir -p "$WORK/logs"
    log=$WORK/logs/$(date +%Y%m%d-%H%M%S)-$stage.log
    : >"$log"
    SSV4_DETACHED=1 setsid nohup bash "$0" "$stage" "$@" >>"$log" 2>&1 </dev/null &
    pid=$!
    echo "arka planda (pid $pid), gunluk: $log   Ctrl-C yalnizca izlemeyi birakir"
    tail --pid="$pid" -n +1 -f "$log"
    wait "$pid"
    exit
fi

exec 9>/tmp/ssv4-runpod.lock
flock -n 9 || die "baska bir ml/runpod.sh calisiyor"

setup() {
    nvidia-smi --query-gpu=name,memory.total,driver_version --format=csv,noheader || die "GPU gorunmuyor"
    [ -x "$python" ] || python3 -m venv --system-site-packages "$WORK/venv"
    "$python" -m pip install -q -r "$repo/ml/requirements.txt"
    [ "$(python3 -c 'import torch; print(torch.__version__)')" = "$("$python" -c 'import torch; print(torch.__version__)')" ] || die "hazir PyTorch'un ustune baska surum gelmis"
    "$python" -c 'import torch; assert torch.cuda.is_available(), "PyTorch GPU goremiyor"; print("PyTorch", torch.__version__, "CUDA", torch.version.cuda, "bf16", torch.cuda.is_bf16_supported())'
}

data() {
    local tests=1
    [ -e "$WORK/tests-passed" ] && tests=0
    TESTS=$tests bash "$repo/synths/SynthV4/DataGen/runpod.sh" --out "$train_set" --clips "$CLIPS" --seed 1
    touch "$WORK/tests-passed"
    TESTS=0 bash "$repo/synths/SynthV4/DataGen/runpod.sh" --out "$val_set" --clips "$VAL" --seed 2
    TESTS=0 bash "$repo/synths/SynthV4/DataGen/runpod.sh" --out "$test_set" --clips "$TEST" --seed 3
}

mel() { for s in "$train_set" "$val_set" "$test_set"; do "$python" "$repo/ml/prepare_mel.py" --data "$s" "$@"; done; }
common=("model=$MODEL" "train=$train_set" "limit=$LIMIT")
benchmark() { "$python" "$repo/ml/benchmark.py" "${common[@]}" "$@"; }
train() { "$python" "$repo/ml/train.py" "${common[@]}" "val=$val_set" "out=$run" "$@" --resume; }
evaluate() { "$python" "$repo/ml/evaluate.py" --run "$run" --test "$test_set"; }
export_onnx() { "$python" "$repo/ml/export.py" --run "$run" --out "$run/onnx"; }

stop_pod() {
    [ "$(stat -c %d "$WORK")" != "$(stat -c %d /)" ] || die "$WORK kalici diskte degil, pod durdurulmadi"
    for f in best.pt last.pt log.csv "rapor-$(basename "$test_set")/rapor.html" onnx/model.json; do
        [ -s "$run/$f" ] || die "$run/$f yok, pod durdurulmadi"
    done
    sync
    echo "sonuclar $run altinda, pod durduruluyor"
    runpodctl pod stop "$RUNPOD_POD_ID" || runpodctl stop pod "$RUNPOD_POD_ID"
}

mkdir -p "$sets" "$WORK/runs"
case $stage in
    export) export_onnx ;;
    all)
        if [ "${STOP_POD:-0}" = 1 ]; then
            command -v runpodctl >/dev/null && [ -n "${RUNPOD_POD_ID:-}" ] || die "STOP_POD=1 icin runpodctl ve RUNPOD_POD_ID gerekli"
        fi
        setup; data; mel
        [ -e "$run/last.pt" ] || benchmark "$@"
        train "$@"; evaluate; export_onnx
        if [ "${STOP_POD:-0}" = 1 ]; then stop_pod; fi ;;
    *) "$stage" "$@" ;;
esac
echo "$stage tamam"
