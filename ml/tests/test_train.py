import csv

import pytest
import torch

from config import load_config
from train import load_run, train

CPU = torch.device("cpu")
TINY = ["mel=live", "encoder.width=32", "encoder.depth=1", "encoder.heads=2", "decoder.width=32", "decoder.depth=1", "decoder.heads=2",
        "batch=8", "workers=2", "steps=12", "warmup=4", "val_every=5", "val_clips=20"]


def settings(make_set, out, model, *more):
    return load_config([*TINY, f"model={model}", f"train={make_set(45)}", f"val={make_set(45, seed=2)}", f"out={out}", *more])


def same(a, b):
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(same(a[k], b[k]) for k in a)
    if isinstance(a, (list, tuple)):
        return len(a) == len(b) and all(map(same, a, b))
    return torch.equal(a, b) if isinstance(a, torch.Tensor) else a == b


@pytest.mark.parametrize("model", ["regression", "flow"])
def test_resumed_run_equals_the_whole_one(make_set, tmp_path, model):
    whole = settings(make_set, tmp_path / "whole", model)
    train(whole, CPU)
    broken = settings(make_set, tmp_path / "broken", model)
    train(broken, CPU, stop_at=5)
    with pytest.raises(SystemExit, match="resume"):
        train(broken, CPU)
    with pytest.raises(SystemExit, match="lr"):
        train({**broken, "lr": 1.0}, CPU, resume=True)
    train(broken, CPU, resume=True)
    for name in ("last.pt", "best.pt"):
        a, b = (torch.load(tmp_path / run / name, weights_only=True) for run in ("whole", "broken"))
        assert a["step"] == b["step"]
        for part in ("ear", "model", "ema", "optimizer", "best"):
            assert same(a[part], b[part]), (name, part)
    logs = [[(r["step"], r["val_loss"]) for r in csv.DictReader(open(tmp_path / run / "log.csv")) if r["val_loss"]] for run in ("whole", "broken")]
    assert logs[0] == logs[1] and [int(s) for s, _ in logs[0]] == [5, 10, 12]
    assert all((tmp_path / "whole" / f).exists() for f in ("config.yaml", "data.json", "commit.txt", "log.png"))
    _, _, ear, best = load_run(tmp_path / "whole", CPU)
    assert ear.std.min() >= 1 and not any(p.isnan().any() for p in best.parameters())


def test_same_seed_is_refused(make_set, tmp_path):
    config = settings(make_set, tmp_path / "x", "regression")
    with pytest.raises(ValueError, match="seed"):
        train({**config, "val": config["train"]}, CPU)
