"""Plugin'in C++ araması ile Python'daki search() aynı sesi, notayı ve gürültüyü alınca aynı sonucu veriyor mu?

    python ml/compare_plugin.py --data synths/SynthV4/local/data/deneme-100 --model synths/SynthV4/local/runs/flow-300000/onnx --out KLASOR [--clips 100]
"""
import argparse
import json
import subprocess
from pathlib import Path

import numpy as np
import torch

from data import Dataset, read_audio
from export import open_sessions, search
from mel import LogMel
from metrics import sound_distance, to_audio
from render import BUILD, render

NOTE_SEED, CANDIDATES = 1, 16


def noise_for(clips, spec):
    size = spec["state"][-1]["start"] + spec["state"][-1]["size"]
    return np.stack([np.random.default_rng(i).standard_normal((CANDIDATES, size)).astype(np.float32) for i in range(clips)])


def heard(data, i, skipped):
    """Klibin, plugin baştaki sessizliği kestikten sonraki hali."""
    audio = np.ascontiguousarray(read_audio(data, i), np.float32)
    cut = round(skipped * data.manifest["sample_rate"])
    return np.concatenate([audio[:, cut:], np.zeros_like(audio[:, :cut])], 1)


def in_python(data, clips, model, spec, noise, skipped=None):
    """Aday başına değerler, süreler ve dB: [klip, aday, ...]. clips: sayı ya da klip numaraları."""
    sessions, log_mel = open_sessions(model), LogMel(**{k: v for k, v in spec["mel"].items() if k != "inside"})
    values, seconds, db = [], [], []
    for i in range(clips) if isinstance(clips, int) else clips:
        audio, note = heard(data, i, skipped[i] if skipped is not None else 0), int(data.labels["note"][i])
        _, v, s = search(model, audio[None], np.array([note]), noise[i], spec, sessions)()
        sounds = to_audio(render(v, np.full(len(v), note), s, np.full(len(v), NOTE_SEED))[0], "cpu")
        values.append(v)
        seconds.append(s)
        with torch.inference_mode():
            db.append((log_mel(sounds) - log_mel(torch.from_numpy(audio)[None])).abs().mean((1, 2, 3)).numpy())
            if i < 3:  # aynı sayı, ölçümün kendi fonksiyonuyla
                assert np.abs(sound_distance(sounds, torch.from_numpy(audio)[None].expand(len(sounds), -1, -1), log_mel)[1] - db[-1]).max() < 1e-4
    return np.stack(values), np.stack(seconds), np.stack(db)


def in_plugin(model, jobs, noise, folder):
    """jobs: (nota veya -1, WAV) listesi."""
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "jobs").write_text("".join(f"{note} {NOTE_SEED} {Path(wav).resolve()}\n" for note, wav in jobs), encoding="utf-8")
    noise.tofile(folder / "noise")
    done = subprocess.run([BUILD / "synths/SynthV4/SynthV4Match", model, folder / "jobs", folder / "noise"], capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(done.stderr)
    return [json.loads(line) for line in done.stdout.splitlines()], [json.loads(line) for line in done.stderr.splitlines() if line.startswith("{")]


def wavs(data_folder, clips):
    found = sorted(p for p in (Path(data_folder) / "wav").glob("*.wav") if not p.name.startswith("."))
    if len(found) < clips:
        raise SystemExit(f"{data_folder}: {clips} WAV yok, seti --wav ile uret")
    return found[:clips]


def compare(python, plugin, params, ids):
    """En büyük farklar; değerler parametre aralığına oranla."""
    values, seconds, db = python
    order = [ids.index(p["id"]) for p in params]
    pick = lambda key: np.array([[c[key] for c in r["candidates"]] for r in plugin], np.float64)
    span = np.array([p["max"] - p["min"] for p in params])
    return {"values": float((np.abs(pick("values") - values[..., order]) / span).max()), "seconds": float(np.abs(pick("seconds") - seconds).max()),
            "db": float(np.abs(pick("db") - db).max()), "same_choice": int(sum(r["best"] == b for r, b in zip(plugin, db.argmin(1))))}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--clips", type=int, default=100)
    args = parser.parse_args()
    data, spec, out = Dataset(args.data), json.loads((Path(args.model) / "model.json").read_text(encoding="utf-8")), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    noise, notes = noise_for(args.clips, spec), data.labels["note"][:args.clips]
    plugin, memory = in_plugin(args.model, list(zip(notes, wavs(args.data, args.clips))), noise, out)
    (out / "plugin.json").write_text(json.dumps({"clips": plugin, "memory": memory}))
    python = in_python(data, args.clips, args.model, spec, noise, [r["skipped"] for r in plugin])
    np.savez(out / "python.npz", values=python[0], seconds=python[1], db=python[2])
    print("basi kesilen klipler (ms):", {i: round(r["skipped"] * 1000, 1) for i, r in enumerate(plugin) if r["skipped"]})
    print(compare(python, plugin, data.manifest["params"], spec["params"]))
    best = np.array([r["candidates"][r["best"]]["db"] for r in plugin])
    print(f"python {python[2].min(1).mean():.4f} dB, plugin {best.mean():.4f} dB, ortanca {np.median(best):.2f}, standart hata {best.std(ddof=1) / len(best) ** 0.5:.2f}")
    took = np.array([r["took"] for r in plugin])
    print("sure (encoder, adimlar, calma, uzaklik):", np.median(took, 0).round(3), "toplam", np.median(took.sum(1)).round(2), "bellek", memory)
