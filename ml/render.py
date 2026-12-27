"""Patch'leri gerçek motorda çalar: synths/SynthV4/Render."""
import os
import subprocess
import tempfile
from pathlib import Path

import numpy as np

from data import SCHEMA
from reader import schema_digest

THREADS = os.environ.get("RUNPOD_CPU_COUNT") or str(os.cpu_count())  # konteynerde os.cpu_count() bütün sunucuyu sayar
BUILD = Path(os.environ.get("SSV4_BUILD", Path(__file__).resolve().parents[1] / "cmake-build-release"))


def render(values, note, duration, note_seed, channels=1, samples=176400):
    """(int16 [ses, kanal, örnek], gain, level). DataGen ile aynı yol: aynı etiket bit bit aynı sesi verir."""
    values = np.asarray(values, "<f4")
    jobs = np.empty(len(values), [("note_seed", "<u4"), ("note", "<i4"), ("duration", "<f4"), ("values", "<f4", values.shape[1:])])
    jobs["values"], jobs["note"], jobs["duration"], jobs["note_seed"] = values, note, duration, note_seed
    program = BUILD / "synths" / "SynthV4" / "SynthV4Render"
    if not program.exists():
        raise FileNotFoundError(f"{program} yok. SynthV4Render'i derle veya SSV4_BUILD ile yerini soyle")
    with tempfile.TemporaryDirectory(prefix="ssv4-render-") as folder:
        source, target = Path(folder) / "jobs", Path(folder) / "out"
        source.write_bytes(schema_digest(SCHEMA).encode() + jobs.tobytes())
        done = subprocess.run([program, "--jobs", source, "--out", target, "--channels", str(channels), "--threads", THREADS], capture_output=True, text=True)
        if done.returncode:
            raise RuntimeError(f"SynthV4Render: {done.stderr.strip()}")
        info = np.fromfile(target, "<f4", 2 * len(jobs)).reshape(-1, 2)
        audio = np.fromfile(target, "<i2", offset=info.nbytes).reshape(len(jobs), channels, samples)
    return audio, info[:, 0], info[:, 1]
