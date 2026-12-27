# SynthV4 eğitim hattı

DataGen setini okur, bir sesten 47 parametreyi ve nota süresini bulan modeli eğitir, gerçek motorda ölçer, ONNX'e aktarır. Kararlar: [Notlar/11](../Notlar/11-V4-Kararlar.md), G bölümü.

| Dosya | İş |
|---|---|
| `config.yaml` | bütün ayarlar; komut satırında `anahtar=değer` ile değişir |
| `prepare_mel.py` | seti `<set>-mel` klasörüne çevirir |
| `train.py` | eğitir; `--resume` birebir sürer |
| `benchmark.py` | klip/sn, bellek, veri bekleme, süre tahmini |
| `evaluate.py` | motorda çalıp ölçer; `rapor.html` ve WAV |
| `export.py` | ONNX, `model.json`, PyTorch ile eşleşme, CPU süresi |
| `compare_plugin.py` | plugin'in C++ araması Python'dakiyle aynı mı; süre ve bellek |
| `leading_silence.py` | hedefin başındaki kısa sessizliğin aramaya etkisi |

## RunPod

**Pod:** `runpod/pytorch:3.1.1-cu1281-torch291-ubuntu2404`, tek GPU (24 GB yeter, ör. RTX 4090), en az 16 vCPU (veri üretimi ve ölçüm CPU işidir), `/workspace`'e bağlı kalıcı disk:

| Set | Ses | Mel | Önerilen disk |
|---|---|---|---|
| 10 bin + 2 bin | 4,2 GB | 1,2 GB | 20 GB |
| 100 bin + 2 bin | 36 GB | 10,4 GB | 80 GB |

**Kurulum** (dal önce GitHub'a push edilmiş olmalı; depo büyük, yalnızca gereken klasörler iner):

```bash
cd /workspace && git clone --depth 1 --filter=blob:none --sparse --branch v4-egitim https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling.git SS && cd SS && git sparse-checkout set ml synths/SynthV4
```

**10 bin klip denemesi:** önce hız, sonra hepsi.

```bash
bash ml/runpod.sh setup && bash ml/runpod.sh data && bash ml/runpod.sh mel && bash ml/runpod.sh benchmark steps=20000
```
```bash
bash ml/runpod.sh all steps=20000
```
```bash
MODEL=regression bash ml/runpod.sh all steps=20000
```

**100 bin klip** ve aynı setten öğrenme eğrisi (`LIMIT`):

```bash
CLIPS=100000 bash ml/runpod.sh all steps=100000
```
```bash
CLIPS=100000 LIMIT=30000 bash ml/runpod.sh all steps=100000
```

- Kesilirse aynı komut kaldığı yerden sürer. Ctrl-C yalnızca günlüğü izlemeyi bırakır; günlükler `/workspace/ssv4/logs`.
- Bitince pod'u kapatmak için `all` komutunun başına `END_POD=stop` veya `END_POD=delete` ekle; verilmezse pod açık kalır. Sonuç dosyaları kalıcı diskte tam değilse veya bir adım hata verirse pod **kapanmaz**, ücret işler.
- `END_POD=delete` pod'u kalıcı siler ve yalnızca network volume bağlıyken çalışır: normal volume disk pod'la birlikte silinir, network volume kalır.
- Çekirdek sayısı `RUNPOD_CPU_COUNT`'tan, o yoksa konteynerin cgroup sınırından alınır. Elle vermek için: `RUNPOD_CPU_COUNT=16 bash ml/runpod.sh data`.
- Veri üretimi bitmeden `git pull` yapma: manifest commit'i de tutar, yarım set başka commit'le devam etmez.
- Benchmark "GPU veri bekliyor" derse: `workers=16`, ya da setleri pod'un yerel diskine al: `SETS=/root/ssv4-data`. Orası pod kapanınca silinir, checkpoint ve raporlar `WORK` altında kalır.

**Sonuçları Mac'e indir** (adres ve port pod'un Connect sayfasında):

```bash
scp -r -P PORT root@ADRES:/workspace/ssv4/runs/flow-10000 synths/SynthV4/local/runs/
```

## Mac

Setler `synths/SynthV4/local/data/`, çalışmalar `synths/SynthV4/local/runs/` altında durur; git o klasörü yok sayar. Yalnızca Python ortamı `~/ss-v4-ml/venv` içindedir: T7 exFAT, sembolik bağ desteklemiyor. Ölçüm, motoru `cmake-build-release` içinden çalıştırır; başka yer için `SSV4_BUILD`.

```bash
uv venv --python 3.11 ~/ss-v4-ml/venv && uv pip install --python ~/ss-v4-ml/venv/bin/python torch==2.9.1 -r ml/requirements.txt
```
```bash
cmake -S . -B cmake-build-release -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release && cmake --build cmake-build-release -j8 --target SynthV4Render SynthV4DataGen SynthV4DataGenTests SynthV4Match
```
```bash
~/ss-v4-ml/venv/bin/python -m pytest ml/tests
```

**Plugin'deki model:** `SSV4_MODEL_DIR` (CMake ayarı, varsayılan `synths/SynthV4/local/runs/flow-300000/onnx`) derlemede pakete kopyalanır. Başka bir çalışmayı denemek için onu aktarıp ayarı değiştir:

```bash
cmake -S . -B cmake-build-release -DSSV4_MODEL_DIR="$PWD/synths/SynthV4/local/runs/CALISMA/onnx" && cmake --build cmake-build-release -j8
```
```bash
~/ss-v4-ml/venv/bin/python ml/compare_plugin.py --data synths/SynthV4/local/data/deneme-100 --model synths/SynthV4/local/runs/flow-300000/onnx --out /tmp/karsilastirma
```

Testler dosya dosya ayrı süreçlerde de çalışır. Ezber testi (yaklaşık 3 ve 8 dakika, M2):

```bash
python ml/train.py model=regression train=SET val=SET2 out=RUN --limit 64 batch=32 steps=600 warmup=50 val_every=300 ema=0.99
```
```bash
python ml/train.py model=flow train=SET val=SET2 out=RUN --limit 64 batch=32 steps=1200 warmup=50 val_every=600 ema=0.99 lr=0.0006
```
```bash
python ml/evaluate.py --run RUN --test SET --checkpoint last
```
