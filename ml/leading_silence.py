"""Hedefin başındaki kısa sessizlik aramayı ne kadar bozuyor? Aynı klip ve gürültü, başına 0/10/30/80 ms sessizlik.

    python ml/leading_silence.py --data synths/SynthV4/local/data/deneme-100 --model synths/SynthV4/local/runs/flow-300000/onnx --out KLASOR
"""
import argparse
import json
import wave
from pathlib import Path

import numpy as np
import torch

from codec import to_knob
from compare_plugin import CANDIDATES, NOTE_SEED, in_plugin, noise_for
from data import Dataset, make_codec
from mel import LogMel
from metrics import to_audio
from render import render

PADS = (0, 10, 30, 80)


def write(path, pcm, rate):
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, rate, 0, "NONE", ""))
        f.writeframes(pcm.astype("<i2").tobytes())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--clips", type=int, default=20)
    parser.add_argument("--pads", type=int, nargs="+", default=PADS)
    args = parser.parse_args()
    data, spec, out = Dataset(args.data), json.loads((Path(args.model) / "model.json").read_text(encoding="utf-8")), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    rate, params = data.manifest["sample_rate"], make_codec(data.manifest).params
    k = [p["id"] for p in params].index("env1_attack")
    labels, original = data.labels[:args.clips], np.stack([np.array(data.raw(i))[0] for i in range(args.clips)])
    jobs, noise = [], np.concatenate([noise_for(args.clips, spec)] * len(args.pads))
    for pad in args.pads:
        for i, clip in enumerate(original):
            path = out / f"{i:03}_{pad}ms.wav"
            write(path, np.concatenate([np.zeros(rate * pad // 1000, np.int16), clip]), rate)
            jobs.append((labels["note"][i], path))
    found, _ = in_plugin(args.model, jobs, noise, out)
    (out / "found.json").write_text(json.dumps(found))

    best = [r["candidates"][r["best"]] for r in found]
    values, seconds, note = np.array([b["values"] for b in best]), np.array([b["seconds"] for b in best]), np.tile(labels["note"], len(args.pads))
    log_mel = LogMel(**{a: b for a, b in spec["mel"].items() if a != "inside"})
    played, target = to_audio(render(values, note, seconds, np.full(len(note), NOTE_SEED))[0], "cpu"), to_audio(original, "cpu")[:, None]
    with torch.inference_mode():
        true_db = (log_mel(played) - log_mel(target).repeat(len(args.pads), 1, 1, 1)).abs().mean((1, 2, 3)).numpy()
    shape = (len(args.pads), args.clips)
    knob = lambda v: to_knob(params[k], np.asarray(v, np.float64))
    true = labels["values"][:, k].astype(np.float64)
    attack, cloud = values[:, k].reshape(shape), np.array([[c["values"][k] for c in r["candidates"]] for r in found]).reshape(*shape, CANDIDATES)
    shown, real = np.array([b["db"] for b in best]).reshape(shape), true_db.reshape(shape)
    print("plugin'in kestigi, ms:", {pad: (np.array([r["skipped"] for r in found]).reshape(len(args.pads), -1)[n].mean() * 1000).round(1) for n, pad in enumerate(args.pads)})
    print("sessizlik | attack ms, ortanca (secilen / 16 aday) | attack knob hatasi | knob kaymasi, 16 aday | panelin dB'si | asil klibe dB | fark (standart hata)")
    print(f"etiket    | {np.median(true):7.1f}")
    for n, pad in enumerate(args.pads):
        gap = real[n] - real[0]
        print(f"{pad:4} ms   | {np.median(attack[n]):7.1f} / {np.median(cloud[n]):7.1f} | {np.abs(knob(attack[n]) - knob(true)).mean():.3f} | {(knob(cloud[n]) - knob(cloud[0])).mean():+.3f}"
              f" | {shown[n].mean():5.2f} | {real[n].mean():5.2f} | {gap.mean():+.2f} ({gap.std(ddof=1) / args.clips ** 0.5:.2f})")
    print("\nklip  etiket ms | secilen attack ms, sessizlige gore | asil klibe dB")
    for i in np.argsort(true):
        print(f"{i:4} {true[i]:9.1f} | " + " ".join(f"{attack[n, i]:8.1f}" for n in range(len(args.pads))) + " | " + " ".join(f"{real[n, i]:6.2f}" for n in range(len(args.pads))))
