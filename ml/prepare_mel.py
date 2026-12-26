"""Bir setin bütün mel'lerini <set>-mel altına yazar. Kesilirse aynı komut kaldığı parçadan sürer.

    python ml/prepare_mel.py --data /veri/egitim [channels=2] [mel_settings.hop=441]
"""
import argparse
import json
import os
import shutil
import time
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import torch

from config import load_config, pick_device
from data import mel_folder, mel_manifest, open_set, read_audio
from mel import LogMel


def prepare(folder, channels, mel, device, batch=128, say=print):
    data = open_set(folder, channels)
    out, manifest = mel_folder(folder), mel_manifest(data, channels, mel)
    if (out / "manifest.json").exists():
        if json.loads((out / "manifest.json").read_text()) != manifest:
            raise ValueError(f"{out}: baska bir mel ayariyla veya baska bir setten hazirlanmis, baska klasor kullan veya eskisini kaldir")
    elif out.exists() and any(not p.name.startswith(".") for p in out.iterdir()):
        raise ValueError(f"{out}: bos degil ve mel klasoru de degil")

    one = 2 * int(np.prod(manifest["shape"]))
    count = lambda shard: min(data.per_shard, len(data) - shard * data.per_shard)
    file = lambda shard: out / f"mel-{shard:05d}.bin"
    missing = [i for i in range(data.manifest["shards"]) if not file(i).exists() or file(i).stat().st_size != count(i) * one]
    needed, free = sum(map(count, missing)) * one, shutil.disk_usage(out.parent).free
    if needed * 1.02 > free:
        raise RuntimeError(f"disk yetmiyor: {needed / 1e9:.2f} GB gerekiyor, {free / 1e9:.2f} GB bos")
    out.mkdir(exist_ok=True)
    if not (out / "manifest.json").exists():
        (out / "manifest.json.tmp").write_text(json.dumps(manifest, indent=2))
        os.replace(out / "manifest.json.tmp", out / "manifest.json")

    frontend = LogMel(**mel).to(device)
    start, made = time.perf_counter(), 0
    with ThreadPoolExecutor(os.cpu_count()) as pool, torch.inference_mode():
        read = lambda rows: torch.from_numpy(np.stack(list(pool.map(lambda i: read_audio(data, i), rows))))
        with ThreadPoolExecutor(1) as ahead:
            for shard in missing:
                first = shard * data.per_shard
                groups = [range(a, min(a + batch, first + count(shard))) for a in range(first, first + count(shard), batch)]
                temporary = file(shard).with_suffix(".tmp")
                with open(temporary, "wb") as f:
                    waiting = ahead.submit(read, groups[0])
                    for k in range(len(groups)):
                        audio = waiting.result()
                        if k + 1 < len(groups):
                            waiting = ahead.submit(read, groups[k + 1])
                        f.write(frontend(audio.to(device)).cpu().numpy().astype("<f2").tobytes())
                    f.flush()
                    os.fsync(f.fileno())
                os.replace(temporary, file(shard))
                made += count(shard)
                say(f"parca {shard + 1}/{data.manifest['shards']}  {made / (time.perf_counter() - start):.0f} klip/sn")
    return out


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", required=True)
    parser.add_argument("--device")
    parser.add_argument("settings", nargs="*")
    args = parser.parse_args()
    config = load_config(args.settings)
    prepare(args.data, config["channels"], config["mel_settings"], pick_device(args.device))
