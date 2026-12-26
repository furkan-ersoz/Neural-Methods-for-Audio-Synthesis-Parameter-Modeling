"""Eğitim. Kesilirse aynı komut --resume ile birebir kaldığı yerden sürer.

    python ml/train.py model=flow train=/veri/egitim val=/veri/dogrulama out=/calisma/flow [--limit 10000] [--resume]
"""
import argparse
import copy
import csv
import json
import math
import os
import subprocess
import time
from contextlib import nullcontext
from pathlib import Path

import numpy as np
import torch
import yaml

from config import load_config, pick_device
from data import SCHEMA, Clips, Loader, check_seeds, shuffled
from mel import Ear
from model import build
from reader import schema_digest

FREE = {"train", "val", "out", "steps", "workers", "mel", "bf16", "compile", "val_every", "val_clips", "sample_steps", "guidance"}  # --resume ile değişebilir
LOG_EVERY = 50


def make_model(config, codec, samples):
    shape = (config["channels"], config["mel_settings"]["bands"], samples // config["mel_settings"]["hop"])
    return Ear(config["mel_settings"], config["channels"]), build(config, codec, shape)


def load_run(folder, device, name="best.pt"):
    """(config, checkpoint, ear, EMA ağırlıklı model). Ölçüm ve export bunu kullanır."""
    from data import make_codec
    saved = torch.load(Path(folder) / name, map_location="cpu", weights_only=True)
    if saved["schema_digest"] != schema_digest(SCHEMA):
        raise ValueError(f"{folder}: baska bir parametre semasiyla egitilmis")
    ear, model = make_model(saved["config"], make_codec(saved["manifest"]), saved["manifest"]["clip_samples"])
    ear.load_state_dict(saved["ear"])
    model.load_state_dict(saved["ema"])
    return saved["config"], saved, ear.to(device).eval(), model.to(device).eval()


class Trainer:
    def __init__(self, config, device):
        self.config, self.device = config, device
        cached = config["mel"] == "cached"
        if config["mel"] not in ("cached", "live"):
            raise SystemExit("mel: cached veya live")
        self.train = Clips(config["train"], config["channels"], config["mel_settings"], cached, config["limit"])
        torch.manual_seed(config["seed"])
        self.ear, self.model = make_model(config, self.train.codec, self.train.data.samples)
        self.ear, self.model = self.ear.to(device), self.model.to(device)
        self.ema = copy.deepcopy(self.model).requires_grad_(False)
        self.optimizer = torch.optim.AdamW(self.model.parameters(), config["lr"], weight_decay=config["weight_decay"], fused=device.type == "cuda")
        self.step, self.best = 0, math.inf
        cuda = device.type == "cuda"
        torch.set_float32_matmul_precision("high")
        self.precision = (lambda: torch.autocast("cuda", torch.bfloat16)) if cuda and config["bf16"] else nullcontext
        self.loss = torch.compile(self.model.loss) if cuda and config["compile"] else self.model.loss

    def fit_ear(self):
        rows = np.linspace(0, len(self.train) - 1, min(len(self.train), 4096)).astype(int)
        loader = Loader(self.train, np.array_split(rows, math.ceil(len(rows) / 128)), self.device, self.config["workers"])
        self.ear.fit(batch["source"] for batch in loader)

    def rng(self, *key):  # gürültü CPU'da ve adımdan türetilir: cihazdan ve kesintiden bağımsız
        return torch.Generator().manual_seed(int(np.random.SeedSequence((self.config["seed"], *key)).generate_state(1, np.uint64)[0] >> 1))

    def inputs(self, batch, *key):
        draws = self.model.draw(len(batch["note"]), self.rng(*key))
        return {**batch, "source": self.ear(batch["source"])}, {k: v.to(self.device) for k, v in draws.items()}

    def loader(self, until):
        c = self.config
        return Loader(self.train, (shuffled(len(self.train), c["batch"], s, c["seed"]) for s in range(self.step, until)), self.device, c["workers"])

    def learn(self, batch):
        c, n = self.config, self.step
        lr = c["lr"] * min(1, (n + 1) / c["warmup"]) * (0.01 + 0.99 * (0.5 + 0.5 * math.cos(math.pi * min(1, n / c["steps"]))))
        for group in self.optimizer.param_groups:
            group["lr"] = lr
        batch, draws = self.inputs(batch, 0, n)
        with self.precision():
            loss = self.loss(batch, **draws)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(self.model.parameters(), c["clip_norm"])
        self.optimizer.step()
        self.optimizer.zero_grad(set_to_none=True)
        self.step += 1
        with torch.no_grad():
            torch._foreach_lerp_(list(self.ema.parameters()), list(self.model.parameters()), 1 - min(c["ema"], self.step / (self.step + 9)))
        return loss.detach()

    @torch.no_grad()
    def validate(self, clips):
        rows = np.array_split(np.arange(len(clips)), math.ceil(len(clips) / self.config["batch"]))
        total = 0.0
        for k, batch in enumerate(Loader(clips, rows, self.device, self.config["workers"])):
            batch, draws = self.inputs(batch, 1, k)
            with self.precision():
                total += self.ema.loss(batch, **draws).item() * len(batch["note"])
        return total / len(clips)

    def save(self, path):
        state = {"config": self.config, "manifest": self.train.manifest, "schema_digest": schema_digest(SCHEMA), "step": self.step, "best": self.best,
                 "ear": self.ear.state_dict(), "model": self.model.state_dict(), "ema": self.ema.state_dict(), "optimizer": self.optimizer.state_dict()}
        with open(f"{path}.tmp", "wb") as f:
            torch.save(state, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(f"{path}.tmp", path)

    def restore(self, path):
        saved = torch.load(path, map_location=self.device, weights_only=True)
        changed = [k for k in self.config if k not in FREE and self.config[k] != saved["config"].get(k)]
        if changed or saved["manifest"] != self.train.manifest:
            raise SystemExit(f"{path}: calisma baska ayarlarla veya baska setle baslamis: {changed or 'veri manifesti'}")
        for name in ("ear", "model", "ema", "optimizer"):
            getattr(self, name).load_state_dict(saved[name])
        self.step, self.best = saved["step"], saved["best"]


def plot(rows, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    figure, axis = plt.subplots(figsize=(7, 4))
    for name, label in (("loss", "eğitim"), ("val_loss", "doğrulama")):
        points = [(int(r["step"]), float(r[name])) for r in rows if r[name]]
        axis.plot(*zip(*points), label=label) if points else None
    axis.set(xlabel="adım", ylabel="kayıp", yscale="log")
    axis.legend()
    figure.savefig(path, dpi=120, bbox_inches="tight")
    plt.close(figure)


def commit():
    run = lambda *a: subprocess.run(["git", "-c", "safe.directory=*", *a], cwd=Path(__file__).parent, capture_output=True, text=True).stdout.strip()
    return (run("rev-parse", "HEAD") or "bilinmiyor") + ("-dirty" if run("status", "--porcelain", "--untracked-files=no", "--", ".", "../synths/SynthV4") else "")


def train(config, device, resume=False, stop_at=None):
    out = Path(config["out"])
    if (out / "last.pt").exists() and not resume:
        raise SystemExit(f"{out}: burada bir calisma var, --resume ile sur veya baska klasor ver")
    trainer = Trainer(config, device)
    val = Clips(config["val"], config["channels"], config["mel_settings"], config["mel"] == "cached")
    check_seeds(trainer.train, val)
    val.labels = val.labels[:config["val_clips"]]
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    if (out / "last.pt").exists():
        trainer.restore(out / "last.pt")
        rows = [r for r in csv.DictReader(open(out / "log.csv")) if int(r["step"]) <= trainer.step]
        print(f"{trainer.step}. adimdan suruyor", flush=True)
    else:
        trainer.fit_ear()
    (out / "config.yaml").write_text(yaml.safe_dump(config, sort_keys=False, allow_unicode=True))
    (out / "data.json").write_text(json.dumps({"train": trainer.train.manifest, "val": val.manifest}, indent=1))
    with open(out / "commit.txt", "a") as f:
        f.write(f"adim {trainer.step}: {commit()}\n")
    print(f"{config['model']}: {sum(p.numel() for p in trainer.model.parameters()) / 1e6:.1f} milyon parametre, {len(trainer.train)} klip, {device}", flush=True)

    fields = ["step", "loss", "val_loss", "lr", "clips_per_second", "waiting"]
    until = min(config["steps"], stop_at or config["steps"])
    loader, losses, start, waited = trainer.loader(until), [], time.perf_counter(), 0.0
    with open(out / "log.csv", "w", newline="") as f:
        log = csv.DictWriter(f, fields)
        log.writeheader()
        log.writerows(rows)
        for batch in loader:
            losses.append(trainer.learn(batch))
            last = trainer.step == until
            if trainer.step % LOG_EVERY and trainer.step % config["val_every"] and not last:
                continue
            loss = torch.stack(losses).mean().item()
            if not math.isfinite(loss):
                raise SystemExit(f"{trainer.step}. adimda kayip sonlu degil; son saglam checkpoint {out / 'last.pt'}")
            seconds = time.perf_counter() - start
            row = {"step": trainer.step, "loss": f"{loss:.5f}", "val_loss": "", "lr": f"{trainer.optimizer.param_groups[0]['lr']:.3g}",
                   "clips_per_second": f"{len(losses) * config['batch'] / seconds:.0f}", "waiting": f"{(loader.waited - waited) / seconds:.2f}"}
            if trainer.step % config["val_every"] == 0 or last:
                value = trainer.validate(val)
                row["val_loss"] = f"{value:.5f}"
                better, trainer.best = value < trainer.best, min(value, trainer.best)
                trainer.save(out / "last.pt")
                if better:
                    trainer.save(out / "best.pt")
            log.writerow(row)
            f.flush()
            rows.append(row)
            if row["val_loss"]:
                plot(rows, out / "log.png")
            print("  ".join(f"{k} {v}" for k, v in row.items() if v), flush=True)
            losses, start, waited = [], time.perf_counter(), loader.waited
    return trainer


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--limit", type=int)
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--device")
    parser.add_argument("settings", nargs="*")
    args = parser.parse_intermixed_args()
    config = load_config(args.settings + ([f"limit={args.limit}"] if args.limit else []))
    missing = [k for k in ("train", "val", "out") if not config[k]]
    if missing:
        raise SystemExit(f"eksik ayar: {', '.join(missing)}")
    train(config, pick_device(args.device), args.resume)
