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
- Bitince pod'u durdurmak için başına `STOP_POD=1` ekle. Bir adım hata verirse pod **durmaz**, ücret işler.
- Veri üretimi bitmeden `git pull` yapma: manifest commit'i de tutar, yarım set başka commit'le devam etmez.
- Benchmark "GPU veri bekliyor" derse: `workers=16`, ya da seti pod'un yerel diskine al.

**Sonuçları Mac'e indir** (adres ve port pod'un Connect sayfasında):

```bash
scp -r -P PORT root@ADRES:/workspace/ssv4/runs/flow-10000 ~/ss-v4-ml/runs/
```

## Mac

Ortam, veri ve çalışmalar `~/ss-v4-ml/` altında durur, repo içinde değil.

```bash
uv venv --python 3.11 ~/ss-v4-ml/venv && uv pip install --python ~/ss-v4-ml/venv/bin/python torch==2.9.1 -r ml/requirements.txt
```
```bash
cmake -S . -B ~/ss-v4-ml/build -DCMAKE_BUILD_TYPE=Release -DSMARTSYNTH_BUILD_PLUGIN=OFF && cmake --build ~/ss-v4-ml/build -j8
```
```bash
~/ss-v4-ml/venv/bin/python -m pytest ml/tests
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
