"""Measures the plugin's own search on audio files: prepares the sound, finds the note, draws 16 candidates, plays them
and keeps the nearest, exactly as the plugin does. Every file is measured; nothing is picked.

    python evidence/match.py --build BUILD --model MODEL --out OUT --name NAME --files LIST [--parts 2]

LIST holds one "id<TAB>path" per line. For every sound three baselines are played by the same engine, at the note the
plugin used, and measured with the same log-mel distance:
  mean     the average patch of the training distribution
  random   16 patches drawn from the training distribution: their average, and the best of the 16
The training distribution is taken from a DataGen set (--labels), the seed is fixed.
"""
import argparse, json, os, subprocess, sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "ml"), str(ROOT / "synths" / "SynthV4" / "DataGen")]

parser = argparse.ArgumentParser()
for name in ("build", "model", "out", "name", "files", "labels"):
    parser.add_argument(f"--{name}", required=True)
parser.add_argument("--parts", type=int, default=2)
args = parser.parse_args()
os.environ["SSV4_BUILD"] = args.build

import torch
from data import Clips, Dataset
from evaluate import mean_patch
from mel import LogMel
from metrics import to_audio
from render import render

SAMPLES, CANDIDATES, NOTE_SEED = 176400, 16, 1
out = Path(args.out)
out.mkdir(parents=True, exist_ok=True)
items = [line.split("\t") for line in Path(args.files).read_text(encoding="utf-8").splitlines() if line]
spec = json.loads((Path(args.model) / "model.json").read_text(encoding="utf-8"))
size = spec["state"][-1]["start"] + spec["state"][-1]["size"]
log_mel = LogMel(**{k: v for k, v in spec["mel"].items() if k != "inside"})


def search():
    """The noise of sound i depends only on i, so the split into parts changes nothing."""
    running = []
    for k in range(args.parts):
        rows = list(range(k, len(items), args.parts))
        base = out / f"{args.name}-{k}"
        base.with_suffix(".jobs").write_text("".join(f"-1 {NOTE_SEED} {Path(items[i][1]).resolve()}\n" for i in rows), encoding="utf-8")
        np.stack([np.random.default_rng(i).standard_normal((CANDIDATES, size)).astype(np.float32) for i in rows]).tofile(base.with_suffix(".noise"))
        command = [f"{args.build}/synths/SynthV4/SynthV4Match", args.model, base.with_suffix(".jobs"), base.with_suffix(".noise"), base.with_suffix(".heard")]
        with open(base.with_suffix(".json"), "w") as f:
            running.append((rows, base, subprocess.Popen(command, stdout=f, stderr=subprocess.PIPE, text=True)))
    results, heard = [None] * len(items), np.zeros((len(items), SAMPLES), np.float32)
    for rows, base, process in running:
        message = process.communicate()[1]
        if process.returncode:
            raise RuntimeError(message)
        for i, line in zip(rows, base.with_suffix(".json").read_text().splitlines()):
            results[i] = json.loads(line)
        heard[rows] = np.fromfile(base.with_suffix(".heard"), "<f4").reshape(-1, SAMPLES)
        for ending in (".jobs", ".noise", ".heard", ".json"):
            base.with_suffix(ending).unlink()
    return results, heard


def distance(values, seconds, note, target):
    note = np.full(len(values), note)
    sound = to_audio(render(values, note, seconds, np.full(len(values), NOTE_SEED))[0], "cpu")
    with torch.inference_mode():
        return (log_mel(sound) - log_mel(torch.from_numpy(target)[None, None])).abs().mean((1, 2, 3)).numpy()


results, heard = search()
train = Clips(args.labels, 1, {k: v for k, v in spec["mel"].items() if k != "inside"}, False, None)
mean_values, mean_seconds = mean_patch(train)
labels = train.labels
ids = [p["id"] for p in Dataset(args.labels).manifest["params"]]
rng = np.random.default_rng(1)
table = []
for i, (r, target) in enumerate(zip(results, heard)):
    best = r["candidates"][r["best"]]
    pick = labels[rng.integers(0, len(labels), CANDIDATES)]
    random = distance(pick["values"], pick["duration"], r["note"], target)
    mean = distance(mean_values, mean_seconds, r["note"], target)
    again = distance(np.array([best["values"]], np.float32), np.array([best["seconds"]], np.float32), r["note"], target)[0]
    table.append({"id": items[i][0], "note": r["note"], "detected": r["detected"], "skipped_ms": round(r["skipped"] * 1000, 1), "found": best["db"], "one": r["candidates"][0]["db"],
                  "mean_patch": float(mean[0]), "random": float(random.mean()), "random_best": float(random.min()), "seconds": best["seconds"], "values": best["values"], "took": r["took"]})
    assert abs(again - best["db"]) < 0.02, (items[i][0], again, best["db"])  # Python and the plugin measure the same
heard.astype("<f4").tofile(out / f"{args.name}.heard.f32")
(out / f"{args.name}.json").write_text(json.dumps({"params": ids, "sounds": table}, indent=None))
column = lambda key: np.array([t[key] for t in table])
print(f"{args.name}: {len(table)} sounds")
for key in ("found", "one", "mean_patch", "random", "random_best"):
    x = column(key)
    print(f"  {key:12} mean {x.mean():6.2f}  median {np.median(x):6.2f}")
print(f"  nearer than the best of 16 random patches: {(column('found') < column('random_best')).sum()} of {len(table)}")
