"""Turns the measurements into the files of the project page: sounds (MP3), spectrograms (WebP) and small JSON files.

    python evidence/page_data.py --build BUILD --model MODEL --match FOLDER --sounds FOLDER --diversity FILE --trace FILE
                                 --trace-sound FILE.f32 --chosen FILE --checkpoint best.pt --out FOLDER

The listening examples are not picked by ear. Own sounds and NSynth notes: the best, the 25 %, 50 %, 75 % ranks and the
worst by measured distance. Freesound: all eight are measured, the seven whose licence allows it are playable.
"""
import argparse, csv, json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "ml"), str(ROOT / "synths" / "SynthV4" / "DataGen"), str(ROOT / "evidence")]
parser = argparse.ArgumentParser()
for name in ("build", "model", "match", "sounds", "diversity", "trace", "trace-sound", "chosen", "checkpoint", "out"):
    parser.add_argument(f"--{name}", required=True)
args = parser.parse_args()
os.environ["SSV4_BUILD"] = args.build

import torch
from PIL import Image
from export import open_sessions
from freesound import SOUNDS as FREESOUND
from mel import LogMel
from render import render

RATE, SAMPLES = 44100, 176400
out, match = Path(args.out), Path(args.match)
(out / "audio").mkdir(parents=True, exist_ok=True)
(out / "data").mkdir(exist_ok=True)
(out / "spectrograms").mkdir(exist_ok=True)
spec = json.loads((Path(args.model) / "model.json").read_text())
schema = json.loads((ROOT / "synths/SynthV4/schema/synth_v4.json").read_text())
params = {p["id"]: p for m in schema["modules"] for p in m["params"]}
log_mel = LogMel(**{k: v for k, v in spec["mel"].items() if k != "inside"})
write = lambda name, x: (out / "data" / f"{name}.json").write_text(json.dumps(x, separators=(",", ":")))


def knob(pid, v):
    """0..1 as the knob shows it."""
    p = params[pid]
    if "enum" in p:
        return v / (len(schema["enums"][p["enum"]]) - 1)
    low, high = p["min"], p["max"]
    if p["curve"] == "log":
        return np.log(v / low) / np.log(high / low)
    x = (v - low) / (high - low)
    return np.sqrt(np.maximum(x, 0)) if p["curve"] == "square" else x


def ffmpeg(raw, channels, target, gain, extra=()):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(RATE), "-ac", str(channels), "-i", "-", "-af", f"volume={gain:.3f}dB", *extra, "-b:a", "192k" if channels == 2 else "128k", target],
                   input=raw.astype("<f4").tobytes(), check=True)


def level(*sounds):
    """A gain for each sound: all of them equally loud, at -18 LUFS or as near to it as -1 dBFS true peak allows."""
    found = [loudness(x) for x in sounds]
    shared = min(min(-18, loud - 1 - peak) for loud, peak in found)
    return [shared - loud if loud > -70 else -1 - peak for loud, peak in found]


def loudness(x):
    text = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-f", "f32le", "-ar", str(RATE), "-ac", "1", "-i", "-", "-af", "loudnorm=print_format=json", "-f", "null", "-"], input=x.astype("<f4").tobytes(), capture_output=True).stderr.decode()
    found = json.JSONDecoder().raw_decode(text[text.rindex("{"):])[0]
    return float(found["input_i"]), float(found["input_tp"])


STOPS = np.array([[17, 17, 17], [16, 52, 92], [36, 104, 187], [90, 160, 235], [190, 220, 250], [255, 255, 255]], float)


def picture(sound, target):
    with torch.inference_mode():
        db = log_mel(torch.from_numpy(sound)[None, None].float())[0, 0].numpy()
    x = np.clip((db + 60) / 60, 0, 1)[::-1] * (len(STOPS) - 1)
    i = np.minimum(x.astype(int), len(STOPS) - 2)
    rgb = STOPS[i] + (x - i)[..., None] * (STOPS[i + 1] - STOPS[i])
    Image.fromarray(rgb.astype(np.uint8)).save(target, quality=72, method=6)


# ─── Target and result pairs ───
chosen = json.loads(Path(args.chosen).read_text())
listening, jobs = [], []
RANKS = (("best", 0), ("25 %", .25), ("median", .5), ("75 %", .75), ("worst", 1))
for group in ("real", "own", "nsynth"):
    sounds = json.loads((match / f"{group}.json").read_text())["sounds"]
    heard = np.memmap(match / f"{group}.heard.f32", "<f4", "r").reshape(-1, SAMPLES)
    order = sorted(range(len(sounds)), key=lambda i: sounds[i]["found"])
    if group == "real":
        rows = [(i, None) for i in order if FREESOUND[sounds[i]["id"]]["playable"]]
    else:
        rows = [(order[round(q * (len(order) - 1))], name) for name, q in RANKS]
    for i, rank in rows:
        s = sounds[i]
        key = f"{group}-{s['id'].split('_nota')[0] if group == 'own' else s['id']}"
        result = render([s["values"]], [s["note"]], [s["seconds"]], [1])[0][0, 0].astype(np.float32) / 32768
        jobs.append((key, np.array(heard[i]), result))
        entry = {"group": group, "key": key, "rank": rank, "db": round(s["found"], 2), "random_best": round(s["random_best"], 2), "note": s["note"], "detected": s["detected"]}
        if group == "real":
            entry.update({k: v for k, v in FREESOUND[s["id"]].items() if k != "playable"})
        elif group == "nsynth":
            entry.update(title=s["id"], family=chosen[s["id"]]["instrument_family_str"])
        else:
            entry.update(title=f"Test sound {int(s['id'][:6])}")
        listening.append(entry)


def sound(job):
    key, *pair = job
    for name, x, gain in zip(("target", "result"), pair, level(*pair)):
        ffmpeg(x, 1, out / "audio" / f"{key}-{name}.mp3", gain)
        picture(x, out / "spectrograms" / f"{key}-{name}.webp")


with ThreadPoolExecutor(4) as pool:
    list(pool.map(sound, jobs))
real = json.loads((match / "real.json").read_text())["sounds"]
rows = [{"title": FREESOUND[s["id"]]["title"], "url": FREESOUND[s["id"]]["url"], "found": round(s["found"], 2), "one": round(s["one"], 2), "mean_patch": round(s["mean_patch"], 2), "random": round(s["random"], 2), "random_best": round(s["random_best"], 2)} for s in sorted(real, key=lambda s: s["found"])]
families = {}
for s in json.loads((match / "nsynth.json").read_text())["sounds"]:
    families.setdefault(chosen[s["id"]]["instrument_family_str"], []).append(s)
by_family = sorted(({"family": f, "found": round(float(np.mean([s["found"] for s in x])), 2), "random_best": round(float(np.mean([s["random_best"] for s in x])), 2), "nearer": sum(s["found"] < s["random_best"] for s in x), "of": len(x)} for f, x in families.items()), key=lambda r: r["found"])
totals = {}
for group in ("real", "nsynth", "own"):
    x = json.loads((match / f"{group}.json").read_text())["sounds"]
    totals[group] = {"count": len(x), "nearer": sum(s["found"] < s["random_best"] for s in x), **{k: [round(float(np.mean([s[k] for s in x])), 2), round(float(np.median([s[k] for s in x])), 2)] for k in ("found", "one", "mean_patch", "random", "random_best")}}
write("listen", {"sounds": listening, "freesound": rows, "nsynth": by_family, "totals": totals})

# ─── The 32 steps of one search: what the state would mean as a patch after every step ───
i = next(k for k, s in enumerate(json.loads((match / "real.json").read_text())["sounds"]) if s["id"] == "888523")
sounds = json.loads((match / "real.json").read_text())["sounds"]
target = np.array(np.memmap(match / "real.heard.f32", "<f4", "r").reshape(-1, SAMPLES)[i])
encoder, step, decode = open_sessions(args.model)
size = spec["state"][-1]["start"] + spec["state"][-1]["size"]
x = np.random.default_rng(i).standard_normal((16, size)).astype(np.float32)
summary, nothing = encoder.run(None, {"audio": target[None, None], "note": np.array([sounds[i]["note"]])})
frames, times = [x], np.array(spec["times"], np.float32)
for now, after in zip(times[:-1], times[1:]):
    a, b = (step.run(None, {"state": x, "time": np.array([now]), "summary": s})[0] for s in (summary, nothing))
    x = x + (after - now) * (b + spec["guidance"] * (a - b))
    frames.append(x)
values = np.stack([decode.run(None, {"state": f})[0] for f in frames])  # step, candidate, parameter
where = np.stack([knob(pid, values[:, :, k].astype(float)) for k, pid in enumerate(spec["params"])], -1)
final = np.array(sounds[i]["values"])
ids = json.loads((match / "real.json").read_text())["params"]
best = int(np.argmin(np.abs(values[-1] - final[[ids.index(p) for p in spec["params"]]]).sum(1)))
write("flow", {"params": [params[p]["name"] for p in spec["params"]], "modules": [next(m["name"] for m in schema["modules"] if p in [q["id"] for q in m["params"]]) for p in spec["params"]],
               "best": best, "steps": [[np.round(np.clip(c, 0, 1) * 99).astype(int).tolist() for c in f] for f in where], "db": round(sounds[i]["found"], 2)})

# ─── Random: patches of the 12 seeds, ranges, diversity ───
book = json.loads((Path(args.sounds) / "sounds.json").read_text())
name = lambda pid, v: schema["enums"][params[pid]["enum"]][int(v)][1]
cutoffs = lambda f: f"{f / 1000:.1f} kHz" if f >= 1000 else f"{f:.0f} Hz"


def describe(p):
    """Only what can be heard, from the patch itself."""
    on = {m: p[g] > -60 for m, g in (("b", "osc_b_level"), ("n", "noise_level"))}
    words = [name("osc_a_table", p["osc_a_table"]) + (f" + {name('osc_a_warp_type', p['osc_a_warp_type'])}" if p["osc_a_warp_type"] else "")]
    if on["b"]:
        words.append(f"{name('osc_b_table', p['osc_b_table'])} B")
    if on["n"]:
        words.append("noise")
    words.append("no filter" if not p["filter_type"] else f"{name('filter_type', p['filter_type'])} {cutoffs(p['filter_cutoff'])}")
    words += [f"{label} → {name(t, p[t])}" for label, t, a in (("ENV 2", "env2_target", "env2_amount"), ("LFO 1", "lfo1_target", "lfo1_amount"), ("LFO 2", "lfo2_target", "lfo2_amount")) if p[a] and p[t]]
    words += [label for label, k in (("delay", "delay_mix"), ("reverb", "reverb_mix")) if p[k] > 0]
    return " · ".join(words)


tool = f"{args.build}/synths/SynthV4/SynthV4Play"
draws = {}
for c in ("random", "datagen", "bass", "lead", "pad"):
    lines = subprocess.run([tool, "draw", c, "1", "1000"], capture_output=True, text=True, check=True).stdout.splitlines()
    draws[c] = [p for p in (json.loads(x)["patch"] for x in lines) if p]
ranges = {}
for pid in ("filter_cutoff", "env1_attack", "filter_resonance", "osc_a_unison"):
    p = params[pid]
    ranges[pid] = {"name": p["name"], "unit": p["unit"], "min": p["min"], "max": p["max"], "curve": p["curve"], "bins": {}}
    for c, rows in draws.items():
        v = np.array([r[pid] for r in rows if (pid[:6] != "filter" or r["filter_type"]) and (pid != "osc_a_unison" or r[pid] > 0)], float)
        ranges[pid]["bins"][c] = np.histogram(np.clip(knob(pid, v), 0, 1), np.linspace(0, 1, 41))[0].tolist()
write("random", {"patches": {c: [describe(p) if p else None for p in v] for c, v in book["random"].items()}, "gain": {k: v for k, v in book["gain_db"].items()}, "ranges": ranges, "diversity": json.loads(Path(args.diversity).read_text())})

# ─── Training ───
curves = {}
for m in ("flow", "regression"):
    table = list(csv.DictReader(open(ROOT / f"ml/results/300k/{m}/log.csv")))
    train = np.array([[float(r["step"]), float(r["loss"])] for r in table if r["loss"]])
    n = len(train) // 20 * 20
    curves[m] = {"train": np.round(train[:n].reshape(-1, 20, 2).mean(1), 4).tolist(), "val": [[int(r["step"]), round(float(r["val_loss"]), 4)] for r in table if r["val_loss"]]}
scores = json.loads((ROOT / "ml/results/300k/flow/results.json").read_text())
state = torch.load(args.checkpoint, map_location="cpu", weights_only=False)
write("training", {"curves": curves, "parameters": scores["parameters"], "names": {k: v["name"] for k, v in params.items()}})
weights = state.get("model") or state.get("ema")
print("weights in the checkpoint:", {k: sum(t.numel() for t in v.values() if hasattr(t, "numel")) for k, v in state.items() if isinstance(v, dict) and all(hasattr(t, "numel") for t in v.values()) and v})

# ─── The real-time trace ───
t = json.loads(Path(args.trace).read_text())
from realtime_trace import squeeze
write("trace", squeeze(t, params, schema))
x = np.fromfile(args.trace_sound, "<f4").reshape(-1, 2)
ffmpeg(x, 2, out / "audio" / "trace.mp3", min(12.0, -1 - 20 * np.log10(np.abs(x).max())))
print(len(jobs), "sounds;", {f.name: f.stat().st_size for f in (out / "data").iterdir()})
