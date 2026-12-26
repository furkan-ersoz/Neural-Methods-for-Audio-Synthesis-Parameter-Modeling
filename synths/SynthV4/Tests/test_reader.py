"""C++ ile yazılan setler Python'da birebir okunuyor mu: python test_reader.py SynthV4DataGenTests"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "DataGen"))
from reader import SCHEMA, Dataset  # noqa: E402


def refused(call, word):
    try:
        call()
    except ValueError as error:
        assert word in str(error), error
        return
    raise AssertionError(f"kabul edildi: {word}")


def check(folder, channels):
    data = Dataset(folder)
    lines = Path(str(folder) + ".txt").read_text().splitlines()
    assert len(data) == len(lines) == 45
    names = [p["id"] for m in json.loads(SCHEMA.read_text())["modules"] for p in m["params"]]
    assert data.params == names and len(names) == 47 and len(data.choice_params) == 10
    for i, line in enumerate(lines):
        audio, label = data[i]
        t = line.split()
        assert [int(label["seed"]), int(label["note_seed"]), int(label["rejected"]), int(label["note"])] == [int(x) for x in t[:4]]
        floats = [label["duration"], label["gain"], label["level"], *label["values"], *label["knobs"]]
        assert [float(x) for x in floats] == [float.fromhex(x) for x in t[4:4 + 97]], i
        assert label["choices"].tolist() == [int(x) for x in t[101:111]]
        assert label["choices"].tolist() == [int(label["values"][names.index(c)]) for c in data.choice_params]
        h = 1469598103934665603
        for x in data.raw(i).reshape(-1)[::101].tolist():
            h = ((h ^ (x & 0xFFFF)) * 1099511628211) % 2**64
        assert h == int(t[111]), i
        assert audio.shape == (channels, 176400) and audio.dtype == np.float32
        assert np.array_equal(audio * 32768, data.raw(i))
    note, coarse, fine = data.rejects["note"], *(data.rejects["values"][:, names.index(n)] for n in ("osc_a_coarse", "osc_a_fine"))
    low = 440 * 2 ** ((note + coarse + fine / 100 - 69) / 12) < data.manifest["lowest_hz"]
    assert data.reject_counts["too_low"] == low.sum() > 0 and sum(data.reject_counts.values()) == len(data.rejects)
    return data


with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    subprocess.run([sys.argv[1], "DataGenDump."], env={**os.environ, "SSV4_DUMP": temp}, check=True)
    mono, stereo = check(folder / "mono", 1), check(folder / "stereo", 2)
    mixed = Dataset(folder / "stereo", mono=True)
    for i in range(len(mono)):
        (a, la), (b, lb) = mono[i], mixed[i]
        assert a.shape == b.shape
        limit = (0.5 / la["gain"] + 0.5 / lb["gain"]) / 32768 * 1.001 + 1e-7 / lb["gain"]
        assert np.abs(a / la["gain"] - b / lb["gain"]).max() <= limit, i
    assert np.array_equal(mono[-1][0], mono[44][0])

    other = json.loads(SCHEMA.read_text())
    other["modules"][3]["params"][1]["max"] = 18000
    (folder / "schema.json").write_text(json.dumps(other))
    refused(lambda: Dataset(folder / "mono", schema=folder / "schema.json"), "sema")

    subprocess.run([sys.executable, str(HERE.parent / "DataGen" / "report.py"), str(folder / "mono")], check=True)
    assert (folder / "mono" / "report.png").stat().st_size > 50000

    with open(folder / "mono" / "audio-00001.bin", "r+b") as f:
        f.truncate(1000)
    refused(lambda: Dataset(folder / "mono"), "yarim")
print("test_reader: tamam")
