"""Gerçek eğitim adımlarıyla hız ölçümü, 5 dakikadan kısa.

    python ml/benchmark.py model=flow train=/veri/egitim steps=50000
"""
import argparse
import resource
import sys
import time

import torch

from config import load_config, pick_device
from train import Trainer

WARM, MEASURE = 60, 60  # saniye, en çok


def run(config, device, warm=WARM, measure=MEASURE):
    sync = {"cuda": torch.cuda.synchronize, "mps": torch.mps.synchronize}.get(device.type, lambda: None)
    trainer = Trainer(config, device)
    loader = trainer.loader(10 ** 9)
    batches = iter(loader)
    start = time.perf_counter()
    for k in range(20):  # derleme ve ilk bellek ayırmaları sayılmaz
        trainer.learn(next(batches))
        sync()
        if time.perf_counter() - start > warm:
            break
    start, waited, steps = time.perf_counter(), loader.waited, 0
    while steps < 300 and time.perf_counter() - start < measure:
        trainer.learn(next(batches))
        steps += 1
        if steps % 10 == 0:
            sync()
    sync()
    seconds = time.perf_counter() - start
    memory = {"cuda": torch.cuda.max_memory_allocated, "mps": torch.mps.driver_allocated_memory}.get(
        device.type, lambda: resource.getrusage(resource.RUSAGE_SELF).ru_maxrss * (1 if sys.platform == "darwin" else 1024))()
    batches.close()
    return {"clips_per_second": steps * config["batch"] / seconds, "memory_gb": memory / 1e9, "waiting": (loader.waited - waited) / seconds,
            "hours": config["steps"] * seconds / steps / 3600}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--device")
    parser.add_argument("settings", nargs="*")
    args = parser.parse_intermixed_args()
    config, device = load_config(args.settings), pick_device(args.device)
    r = run(config, device)
    print(f"{config['model']}, {device}, grup {config['batch']}, mel {config['mel']}")
    print(f"hiz            {r['clips_per_second']:.0f} klip/sn")
    print(f"bellek         {r['memory_gb']:.1f} GB")
    print(f"veri bekleme   %{100 * r['waiting']:.0f}")
    print(f"{config['steps']} adim    {r['hours']:.1f} saat")
    if r["waiting"] > 0.1:
        print("DIKKAT: GPU veri bekliyor. workers degerini artir, mel=cached kullan veya seti yerel diske al.")
