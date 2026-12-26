import json

import numpy as np
import pytest
import torch

from data import Dataset, make_codec
from evaluate import evaluate, heard_note
from metrics import parameter_scores
from test_train import settings
from train import train

CPU = torch.device("cpu")


@pytest.mark.parametrize("model", ["regression", "flow"])
def test_report_and_baselines(make_set, tmp_path, model):
    config = settings(make_set, tmp_path / "run", model, "sample_steps=2")
    train(config, CPU)
    result = evaluate(tmp_path / "run", make_set(45, seed=3), CPU, clips=12)
    sound = result["sound"]
    assert len(sound) == 4 + (4 if model == "flow" else 2)
    best = sound["doğru etiket, başka nota seed'i"]
    assert best["mel"] < 2 and all(best["mel"] < v["mel"] for k, v in sound.items() if v is not best)
    if model == "flow":
        for condition in ("gerçek nota", "duyulan perde"):
            assert sound[f"flow, 16 adaydan en yakını ({condition})"]["mel"] < sound[f"flow, 1 aday ({condition})"]["mel"]
    folder = tmp_path / "run" / "rapor-data"
    assert len(list(folder.glob("*.wav"))) == 2 * 3 * 4 and (folder / "rapor.html").exists()
    json.loads((folder / "results.json").read_text())
    with pytest.raises(ValueError, match="seed"):
        evaluate(tmp_path / "run", make_set(300, seed=1), CPU, clips=5)


def test_scores_skip_inert_parameters(make_set):
    data = Dataset(make_set(300))
    labels, codec = data.labels, make_codec(data.manifest)
    values = labels["values"].copy()
    inert = codec.inert(values, labels["note"], labels["duration"])
    numbers, choices = parameter_scores(codec, values, labels["duration"], labels)
    assert all(abs(v["r2"] - 1) < 1e-6 for v in numbers.values()) and all(v["accuracy"] == v["balanced"] == 1 for v in choices.values())
    for i, p in enumerate(codec.params):
        values[inert[:, i], i] = p["max"]
    assert parameter_scores(codec, values, labels["duration"], labels) == (numbers, choices)
    heard = heard_note(labels, codec)
    pitch = labels["note"] + labels["values"][:, codec.index["osc_a_coarse"]]
    assert heard.min() >= 24 and heard.max() <= 84 and not ((heard - pitch) % 12).any()
    inside = (pitch >= 24) & (pitch <= 84)
    assert np.array_equal(heard[inside], pitch[inside])
