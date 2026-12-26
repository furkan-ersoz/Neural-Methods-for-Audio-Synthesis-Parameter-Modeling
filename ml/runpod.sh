#!/usr/bin/env bash
# RunPod'da eğitim hattı. Kesilirse aynı komut kaldığı yerden sürer; SSH kopsa da çalışma durmaz.
#   bash ml/runpod.sh all                      bütün adımlar
#   bash ml/runpod.sh setup|data|mel|benchmark|train|evaluate|export
#   MODEL=flow CLIPS=10000 bash ml/runpod.sh train batch=256 steps=20000     (sondakiler config ayarı)
# Ortam: WORK, SETS, MODEL, CLIPS, LIMIT, VAL, TEST, RUN, END_POD=stop|delete (yalnızca all bitince pod'u durdurur veya siler)
set -euo pipefail

if [ -r /etc/rp_environment ]; then # etkileşimsiz SSH kabuğu RunPod'un değişkenlerini görmeyebilir
    given=$(export -p)
    set +eu
    . /etc/rp_environment
    set -eu
    eval "$given" # komut satırında verilenler dosyadakini ezer
fi

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-/workspace/ssv4}
MODEL=${MODEL:-flow}
CLIPS=${CLIPS:-10000}
LIMIT=${LIMIT:-$CLIPS}
VAL=${VAL:-1000}
TEST=${TEST:-1000}
run=$WORK/runs/${RUN:-$MODEL-$LIMIT}
sets=${SETS:-$WORK/data}
train_set=$sets/train-$CLIPS val_set=$sets/val-$VAL test_set=$sets/test-$TEST
export SSV4_BUILD=$WORK/build BUILD=$WORK/build PIP_CACHE_DIR=$WORK/pip-cache PYTHONUNBUFFERED=1
python=$WORK/venv/bin/python

stage=${1:-}
case $stage in setup|data|mel|benchmark|train|evaluate|export|all) shift ;; *) sed -n '2,6p' "$0"; exit 2 ;; esac

die() { echo "HATA: $*" >&2; exit 1; }

cores() { # nproc konteynerin işlemci sınırını bilmez
    local all quota=max period=100000 cgroup=/sys/fs/cgroup
    all=$(nproc)
    if [ -r $cgroup/cpu.max ]; then
        read -r quota period <$cgroup/cpu.max
    elif [ -r $cgroup/cpu/cpu.cfs_quota_us ]; then
        quota=$(cat $cgroup/cpu/cpu.cfs_quota_us) period=$(cat $cgroup/cpu/cpu.cfs_period_us)
    fi
    if [ "$quota" != max ] && [ "$quota" -gt 0 ]; then
        quota=$(((quota + period - 1) / period))
        [ "$quota" -ge "$all" ] || all=$quota
    fi
    echo "$all"
}
RUNPOD_CPU_COUNT=${RUNPOD_CPU_COUNT:-$(cores)}
export RUNPOD_CPU_COUNT # DataGen/runpod.sh ve ml/render.py bunu okur

case ${END_POD:-} in
    '') ;;
    stop|delete)
        command -v runpodctl >/dev/null && [ -n "${RUNPOD_POD_ID:-}" ] || die "END_POD icin runpodctl ve RUNPOD_POD_ID gerekli"
        [ "$END_POD" = stop ] || [ -n "${RUNPOD_VOLUME_ID:-}" ] || die "END_POD=delete yalnizca network volume bagliyken: pod silinince volume disk de silinir (RUNPOD_VOLUME_ID bos)" ;;
    *) die "END_POD stop veya delete olmali" ;;
esac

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
    export PATH=$WORK/venv/bin:$PATH # apt'nin matplotlib'i imajdaki numpy 2 ile açılmıyor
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

end_pod() {
    [ "$(stat -c %d "$WORK")" != "$(stat -c %d /)" ] || die "$WORK kalici diskte degil, pod kapatilmadi"
    for f in best.pt last.pt log.csv "rapor-$(basename "$test_set")/rapor.html" onnx/model.json; do
        [ -s "$run/$f" ] || die "$run/$f yok, pod kapatilmadi"
    done
    sync
    echo "sonuclar $run altinda, pod kapatiliyor ($END_POD)"
    if [ "$END_POD" = stop ]; then
        runpodctl pod stop "$RUNPOD_POD_ID" || runpodctl stop pod "$RUNPOD_POD_ID"
    else
        runpodctl pod delete "$RUNPOD_POD_ID"
    fi
}

mkdir -p "$sets" "$WORK/runs"
case $stage in
    export) export_onnx ;;
    all)
        setup; data; mel
        [ -e "$run/last.pt" ] || benchmark "$@"
        train "$@"; evaluate; export_onnx
        if [ -n "${END_POD:-}" ]; then end_pod; fi ;;
    *) "$stage" "$@" ;;
esac
echo "$stage tamam"
