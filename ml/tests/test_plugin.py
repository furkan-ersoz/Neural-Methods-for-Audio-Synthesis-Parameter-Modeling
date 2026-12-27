import json
from pathlib import Path

import numpy as np
import pytest

from compare_plugin import compare, in_plugin, in_python, noise_for, wavs
from data import Dataset
from render import BUILD

MODEL = Path(__file__).resolve().parents[2] / "synths/SynthV4/local/runs/flow-300000/onnx"


@pytest.mark.skipif(not (MODEL / "distance.onnx").exists() or not (BUILD / "synths/SynthV4/SynthV4Match").exists(), reason="model veya SynthV4Match yok")
def test_the_plugin_searches_like_python(make_set, tmp_path):
    folder, clips = make_set(4, seed=9, wav=4), 4
    data, spec = Dataset(folder), json.loads((MODEL / "model.json").read_text(encoding="utf-8"))
    noise = noise_for(clips, spec)
    python = in_python(data, clips, MODEL, spec, noise)
    plugin, _ = in_plugin(MODEL, list(zip(data.labels["note"], wavs(folder, clips))), noise, tmp_path)
    result = compare(python, plugin, data.manifest["params"], spec["params"])
    assert result["values"] < 1e-3 and result["seconds"] < 1e-3 and result["db"] < 0.02 and result["same_choice"] == clips, result
    assert all(r["skipped"] == 0 for r in plugin) and np.isfinite(python[2]).all()
