"""Picks 200 notes from the NSynth test set: the same number from every instrument family, seed 1. Nothing is listened to.

    python evidence/pick_nsynth.py nsynth-test.jsonwav.tar.gz OUT
"""
import json, sys, tarfile
from pathlib import Path

import numpy as np

archive, out = sys.argv[1], Path(sys.argv[2])
(out / "wav").mkdir(parents=True, exist_ok=True)
with tarfile.open(archive) as tar:
    notes = json.load(tar.extractfile("nsynth-test/examples.json"))
families = sorted({n["instrument_family_str"] for n in notes.values()})
rng, each = np.random.default_rng(1), 200 // len(families)
chosen = [str(name) for f in families for name in rng.choice(sorted(k for k, n in notes.items() if n["instrument_family_str"] == f), each, replace=False)]
with tarfile.open(archive) as tar:
    for member in tar:
        if member.name.endswith(".wav") and Path(member.name).stem in set(chosen):
            (out / "wav" / Path(member.name).name).write_bytes(tar.extractfile(member).read())
(out / "files.tsv").write_text("".join(f"{n}\t{(out / 'wav' / (n + '.wav')).resolve()}\n" for n in chosen))
(out / "chosen.json").write_text(json.dumps({n: {k: notes[n][k] for k in ("pitch", "velocity", "instrument_str", "instrument_family_str", "instrument_source_str")} for n in chosen}, indent=0))
print(len(notes), "notes,", len(families), "families,", len(chosen), "chosen")
