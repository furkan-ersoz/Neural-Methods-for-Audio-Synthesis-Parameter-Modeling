"""Renders the listening examples of the project page with the real engine (SynthV4Play). No EQ, reverb or compression is
added afterwards; only the level of a finished file is changed, by one factor, to about -18 LUFS with peaks below -1 dBFS.

    python evidence/sounds.py --build BUILD --out OUT [--wav FOLDER]

Writes MP3 files (192 kbps) and sounds.json, which holds the patch of every example.
"""
import argparse
import json
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--build", required=True)
parser.add_argument("--out", required=True)
args = parser.parse_args()
TOOL = f"{args.build}/synths/SynthV4/SynthV4Play"
out = Path(args.out)
work = out / "wav"
work.mkdir(parents=True, exist_ok=True)

lines = lambda *a: [json.loads(x) for x in subprocess.run([TOOL, *a], capture_output=True, text=True, check=True).stdout.splitlines()]
factory = {p["name"]: p for p in lines("factory")}
beat = lambda bpm: 60 / bpm


def steps(bpm, grid, pattern, gate=0.9, velocity=100, start=0.0):
    """Notes one after another; pattern items are a note, a (note, velocity) pair, a chord tuple in a list, or None."""
    slot, found = beat(bpm) * grid, []
    for i, item in enumerate(pattern):
        if item is None:
            continue
        notes, v = (item, velocity) if isinstance(item, list) else ([item[0]], item[1]) if isinstance(item, tuple) else ([item], velocity)
        found += [(start + i * slot, slot * gate, n, v) for n in notes]
    return found


b = beat(100)
CHARACTERS = {  # preset, seconds, notes
    "bass": ("Acid Line", 6.2, steps(124, 0.25, [33, 33, (45, 120), 33, None, 36, (45, 115), 31, 33, 33, (48, 120), 33, None, 43, 36, 31] * 3, 0.8)),
    "lead": ("Sync Scream", 7.0, [(0, b, 64, 105), (b, b / 2, 67, 95), (1.5 * b, 1.4 * b, 71, 112), (3 * b, b / 2, 69, 95), (3.5 * b, b / 2, 67, 92), (4 * b, 1.4 * b, 64, 104), (5.5 * b, b / 2, 62, 92), (6 * b, 2.4 * b, 64, 115)]),
    "pad": ("Warm Horizon", 10.0, [(0, 3.3, n, 90) for n in (45, 57, 60, 64, 71)] + [(3.3, 3.6, n, 92) for n in (41, 57, 60, 64, 69)]),
    "pluck": ("Dew Drops", 7.5, steps(108, 0.5, [69, 76, 72, 81, 79, 76, 72, 74, 65, 72, 77, 81], 0.5)),
    "key": ("Electric Tine", 8.0, [(0, 1.7, n, 88) for n in (50, 57, 60, 65, 69)] + [(1.8, 0.35, 72, 96), (2.2, 0.35, 69, 84)] + [(2.6, 1.7, n, 90) for n in (43, 59, 62, 65, 69)] + [(4.4, 0.35, 74, 96)] + [(4.9, 2.1, n, 86) for n in (48, 55, 59, 64, 67)]),
    "bell": ("Crystal Bell", 9.0, [(0, 1.0, 72, 96), (0.55, 1.0, 79, 88), (1.1, 1.0, 76, 90), (1.65, 1.0, 84, 104), (2.75, 1.0, 81, 90), (3.3, 1.0, 76, 84), (3.85, 2.0, 74, 98)]),
    "effect": ("Robot Talk", 6.0, [(0, 1.0, 57, 100), (1.15, 0.5, 52, 100), (1.8, 0.5, 60, 105), (2.45, 1.9, 57, 100)]),
}

# A patch made for this page, so that every module has something to do. Each step switches on one more part of it; the
# values of the finished patch never change. Until the envelope step the amp envelope is a plain gate.
GATE = dict(env1_attack=2, env1_decay=300, env1_sustain=100, env1_release=30)
LAYERS = [
    ("OSC A", dict(osc_a_table=0, osc_a_position=50, osc_a_unison=14, osc_a_level=-11, filter_type=0, **GATE)),
    ("+ OSC B", dict(osc_b_table=1, osc_b_position=35, osc_b_coarse=-12, osc_b_fine=4, osc_b_level=-15)),
    ("+ Filter", dict(filter_type=2, filter_cutoff=620, filter_resonance=38, filter_drive=4, filter_keytrack=40)),
    ("+ Envelopes", dict(env1_attack=1, env1_decay=520, env1_sustain=18, env1_release=240, env2_attack=1, env2_decay=300, env2_sustain=0, env2_release=200, env2_target=5, env2_amount=46)),
    ("+ LFO", dict(lfo1_rate=0.42, lfo1_shape=0, lfo1_amount=42, lfo1_target=5, lfo2_rate=5.2, lfo2_shape=1, lfo2_amount=30, lfo2_target=2)),
    ("+ Effects", dict(delay_time=375, delay_feedback=42, delay_mix=26, reverb_decay=2.6, reverb_tone=7000, reverb_mix=24)),
]
LAYER_NOTES = steps(80, 0.25, [45, 57, 64, 60, 69, 64, 72, 57, 41, 53, 60, 64, 69, 60, 72, 65], 0.8) + steps(80, 0.25, [43, 55, 62, 59, 67, 62, 71, 74], 0.8, start=3.0)

# The same short phrase for every seed, around the note where the plugin's Random button listens to that character.
PHRASES = {
    "random": (4.5, [(0, 0.9, 57, 100), (1.1, 0.35, 60, 100), (1.5, 0.35, 64, 100), (1.9, 1.2, 57, 100)]),
    "datagen": (4.5, [(0, 0.9, 57, 100), (1.1, 0.35, 60, 100), (1.5, 0.35, 64, 100), (1.9, 1.2, 57, 100)]),
    "bass": (3.6, [(0, 0.22, 36, 110), (0.26, 0.22, 36, 90), (0.52, 0.45, 48, 112), (1.04, 0.22, 34, 96), (1.3, 0.22, 36, 96), (1.56, 0.45, 43, 104), (2.08, 0.7, 36, 112)]),
    "lead": (4.2, [(0, 0.4, 67, 100), (0.42, 0.2, 70, 92), (0.63, 0.75, 74, 110), (1.42, 0.2, 72, 94), (1.63, 0.2, 70, 92), (1.84, 1.1, 67, 106)]),
    "pad": (7.0, [(0, 3.6, n, 92) for n in (45, 57, 60, 64)]),
}
SEEDS = 12


def job(name, seconds, patch, notes):
    values = " ".join(f"{k}={v:.9g}" for k, v in patch.items())
    played = " ".join(f"{a:.4f}:{d:.4f}:{n}:{v}" for a, d, n, v in notes)
    return f"wav {(work / name).resolve()}.wav {seconds}\npatch {values}\nnotes {played}\n"


jobs, book = [], {"characters": {}, "layers": [], "random": {}}
for key, (preset, seconds, notes) in CHARACTERS.items():
    jobs.append(job(f"char-{key}", seconds, factory[preset]["patch"], notes))
    book["characters"][key] = {"preset": preset, "patch": factory[preset]["patch"]}
patch = {}
for i, (title, more) in enumerate(LAYERS):
    patch = {**patch, **more}
    jobs.append(job(f"layer-{i}", 8.0 if i == 5 else 6.0, patch, LAYER_NOTES))
    book["layers"].append({"title": title, "adds": more})
for key, (seconds, notes) in PHRASES.items():
    drawn = lines("draw", key, "1", str(SEEDS))
    book["random"][key] = [d["patch"] for d in drawn]
    jobs += [job(f"rnd-{key}-{d['seed']:02d}", seconds, d["patch"], notes) for d in drawn if d["patch"]]
(work / "jobs").write_text("\n".join(jobs))
subprocess.run([TOOL, "play", work / "jobs"], check=True)


def loudness(path):
    text = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", path, "-af", "loudnorm=print_format=json", "-f", "null", "-"], capture_output=True, text=True).stderr
    found = json.JSONDecoder().raw_decode(text[text.rindex("{"):])[0]
    return float(found["input_i"]), float(found["input_tp"])


def finish(names, wanted=-18.0, top=-1.0):
    """One gain for all the names given together, so that steps of one example keep their own differences."""
    levels = [loudness(work / f"{n}.wav") for n in names]
    gain = min(wanted - max(i for i, _ in levels), top - max(t for _, t in levels)) if max(i for i, _ in levels) > -70 else 0
    for n in names:
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", work / f"{n}.wav", "-af", f"volume={gain:.3f}dB", "-ar", "44100", "-b:a", "192k", out / f"{n}.mp3"], check=True)
    return gain


gains = {}
GROUPS = [[f"char-{k}"] for k in CHARACTERS] + [[f"layer-{i}" for i in range(len(LAYERS))]] + [[f"rnd-{k}-{s:02d}"] for k in PHRASES for s in range(1, SEEDS + 1)]
with ThreadPoolExecutor(4) as pool:
    for group, gain in zip(GROUPS, pool.map(finish, GROUPS)):
        gains.update({n: round(gain, 1) for n in group})
book["gain_db"] = gains
(out / "sounds.json").write_text(json.dumps(book))
print(len(gains), "files, gain from", min(gains.values()), "to", max(gains.values()), "dB")
