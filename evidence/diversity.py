"""How different are the Random patches from each other? 500 seeds of every character, all played on the same note, and the
log-mel distance between random pairs, next to the same number for the 30 factory presets.

    python evidence/diversity.py --build BUILD --out FILE.json
"""
import argparse, json, subprocess, sys, tempfile
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ml"))
from mel import LogMel

COUNT, NOTE, SAMPLES, PAIRS = 500, 48, 4 * 44100, 20000
parser = argparse.ArgumentParser()
parser.add_argument("--build", required=True)
parser.add_argument("--out", required=True)
args = parser.parse_args()
ear = LogMel(sample_rate=44100, n_fft=2048, hop=441, bands=128, low=30, high=20000, floor_db=-60)


def pictures(name):
    with tempfile.TemporaryDirectory() as folder:
        file = Path(folder) / "x"
        subprocess.run([f"{args.build}/synths/SynthV4/SynthV4Play", "embed", name, str(COUNT), file, str(NOTE)], check=True, capture_output=True)
        sound = np.memmap(file, "<f4", "r").reshape(-1, SAMPLES)
        parts = []
        for rows in np.array_split(np.arange(len(sound)), max(1, len(sound) // 50)):
            x = torch.from_numpy(np.array(sound[rows]))
            x = x * (0.8913 / x.abs().amax(1, keepdim=True).clamp_min(1e-6))  # -1 dBFS, as everywhere else
            with torch.inference_mode():
                parts.append(ear(x[:, None])[:, 0].half())
        return torch.cat(parts)


table = {}
for name in ("factory", "random", "datagen", "bass", "lead", "pad"):
    mel = pictures(name)
    rng = np.random.default_rng(1)
    if len(mel) < 100:
        a, b = np.triu_indices(len(mel), 1)
    else:
        a = rng.integers(0, len(mel), PAIRS)
        b = (a + rng.integers(1, len(mel), PAIRS)) % len(mel)
    gap = np.concatenate([(mel[a[r]].float() - mel[b[r]].float()).abs().mean((1, 2)).numpy() for r in np.array_split(np.arange(len(a)), max(1, len(a) // 200))])
    table[name] = {"patches": len(mel), "pairs": len(a), "mean": float(gap.mean()), **{f"p{q}": float(np.percentile(gap, q)) for q in (1, 5, 25, 50, 75, 95)}, "min": float(gap.min()),
                   "histogram": np.histogram(gap, np.arange(0, 41, 1), density=True)[0].round(5).tolist()}
    print(f"{name:8} {len(mel):4} patches  median {np.median(gap):5.1f} dB  5%..95% {np.percentile(gap, 5):5.1f}..{np.percentile(gap, 95):5.1f}  nearest pair {gap.min():.1f}", flush=True)
Path(args.out).write_text(json.dumps(table))
