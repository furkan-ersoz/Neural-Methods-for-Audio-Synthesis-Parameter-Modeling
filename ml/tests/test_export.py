import json

import numpy as np
import onnxruntime
import pytest
import torch

from config import load_config
from data import Clips
from export import OPSET, compare, session
from test_train import settings
from train import load_run, train


@pytest.mark.parametrize("model", ["regression", "flow"])
def test_onnx_equals_pytorch(make_set, tmp_path, model):
    assert onnxruntime.__version__ == "1.26.0"  # eski plugin'lerin bağlandığı Homebrew sürümü
    config = settings(make_set, tmp_path / "run", model, "sample_steps=8")
    train(config, torch.device("cpu"))
    clips = Clips(config["val"], 1, config["mel_settings"], cached=False).batch(np.array([3]))
    result = compare(tmp_path / "run", tmp_path / "onnx", clips["source"].numpy(), clips["note"].numpy())
    limits = {"summary": 2e-3, "nothing": 0, "one_step": 2e-3, "state": 2e-3, "values": 1e-3, "seconds": 1e-3, "distance": 1e-3}
    for name, value in result.items():
        assert name == "cpu_seconds" or value <= limits[name], result

    spec = json.loads((tmp_path / "onnx" / "model.json").read_text())
    assert spec["opset"] == OPSET and len(spec["params"]) == 47 and spec["state"][-1]["start"] + spec["state"][-1]["size"] == 203
    for file in spec["files"].values():
        s = session(tmp_path / "onnx" / file["file"])
        assert [x.name for x in s.get_inputs()] == [x["name"] for x in file["inputs"]]
    if model == "flow":
        assert set(spec["files"]) == {"encoder", "flow_step", "decode", "distance"} and len(spec["times"]) == 9
        _, _, _, trained = load_run(tmp_path / "run", torch.device("cpu"))
        for count in (1, 5):
            x, time, summary = torch.randn(count, 203), torch.tensor([0.3]), torch.randn(1, 201, 32)
            got = session(tmp_path / "onnx" / "flow_step.onnx").run(None, {"state": x.numpy(), "time": time.numpy(), "summary": summary.numpy()})[0]
            with torch.inference_mode():
                want = trained.velocity(x, time.expand(count), summary.expand(count, -1, -1)).numpy()
            assert got.shape == (count, 203) and np.abs(got - want).max() < 2e-3
            values, seconds = session(tmp_path / "onnx" / "decode.onnx").run(None, {"state": x.numpy()})
            assert values.shape == (count, 47) and seconds.shape == (count,)
