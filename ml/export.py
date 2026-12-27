"""En iyi checkpoint'i ONNX'e aktarır, PyTorch ile karşılaştırır, CPU süresini ölçer.

    python ml/export.py --run /calisma/flow --out /calisma/flow/onnx [guidance=2 sample_steps=32]
"""
import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np
import onnxruntime
import torch
from torch import nn
from torch.export import Dim

from config import load_config
from flow import integrate, schedule
from metrics import sound_distance
from train import load_run

OPSET = 18
CPU = torch.device("cpu")


class Listen(nn.Module):
    def __init__(self, ear, model):
        super().__init__()
        self.ear, self.model = ear, model

    def forward(self, audio, note):
        summary = self.model.encoder(self.ear(audio), note)
        return summary, self.model.nothing.expand_as(summary)


class Step(nn.Module):
    def __init__(self, model):
        super().__init__()
        self.model = model

    def forward(self, state, time, summary):
        return self.model.velocity(state, time.expand(state.shape[0]), summary)


class Decode(nn.Module):
    def __init__(self, codec):
        super().__init__()
        self.codec = codec

    def forward(self, state):
        return self.codec.decode(state)


class Distance(nn.Module):
    """metrics.sound_distance'ın log-mel farkı: aday sesler ve tek hedef -> dB, aday başına."""

    def __init__(self, ear):
        super().__init__()
        self.mel = ear.mel

    def forward(self, sounds, target):
        return (self.mel(sounds) - self.mel(target)).abs().mean((1, 2, 3))


class Whole(nn.Module):
    def __init__(self, ear, model, codec):
        super().__init__()
        self.ear, self.model, self.codec = ear, model, codec

    def forward(self, audio, note):
        return self.codec.decode(self.model(self.ear(audio), note))


def session(path):
    return onnxruntime.InferenceSession(str(path), providers=["CPUExecutionProvider"])


def open_sessions(folder):
    return [session(Path(folder) / f"{name}.onnx") for name in ("encoder", "flow_step", "decode")]


def search(folder, audio, note, noise, spec, sessions=None):
    """Plugin'in yapacağı arama: özet bir kez, sonra adımlar, en son çözme."""
    encoder, step, decode = sessions or open_sessions(folder)

    def run():
        summary, nothing = encoder.run(None, {"audio": audio, "note": note})
        x, times, guidance = noise, np.array(spec["times"], np.float32), spec["guidance"]
        for now, after in zip(times[:-1], times[1:]):
            with_sound, without = (step.run(None, {"state": x, "time": np.array([now]), "summary": s})[0] for s in (summary, nothing))
            x = x + (after - now) * (without + guidance * (with_sound - without))
        return x, *decode.run(None, {"state": x})
    return run


def export(run, out, overrides=None, say=print):
    from data import make_codec
    config, saved, ear, model = load_run(run, CPU)
    config, manifest = {**config, **(overrides or {})}, saved["manifest"]
    codec, out = make_codec(manifest), Path(out)
    out.mkdir(parents=True, exist_ok=True)
    audio, note = torch.zeros(1, config["channels"], manifest["clip_samples"]), torch.tensor([60])
    files = {}

    def write(name, module, inputs, input_names, output_names, dynamic=None):
        with torch.inference_mode(False), torch.no_grad():
            torch.onnx.export(module.eval(), inputs, out / f"{name}.onnx", input_names=input_names, output_names=output_names, opset_version=OPSET,
                              dynamo=True, dynamic_shapes=dynamic, external_data=False, verbose=False)
        s = session(out / f"{name}.onnx")
        describe = lambda items: [{"name": x.name, "shape": x.shape, "type": x.type} for x in items]
        files[name] = {"file": f"{name}.onnx", "inputs": describe(s.get_inputs()), "outputs": describe(s.get_outputs())}
        say(f"{name}.onnx  {(out / f'{name}.onnx').stat().st_size / 1e6:.1f} MB")

    if config["model"] == "regression":
        write("regression", Whole(ear, model, codec), (audio, note), ["audio", "note"], ["values", "seconds"])
    else:
        count = Dim("candidates", min=2, max=1024)  # aktarıcı 1'i sabit sayar; çıkan dosya 1 adayla da çalışır, test ediliyor
        state = torch.zeros(16, codec.size)
        write("encoder", Listen(ear, model), (audio, note), ["audio", "note"], ["summary", "nothing"])
        write("flow_step", Step(model), (state, torch.zeros(1), torch.zeros(1, 1 + model.encoder.front.count, config["encoder"]["width"])),
              ["state", "time", "summary"], ["velocity"], {"state": {0: count}, "time": None, "summary": None})
        write("decode", Decode(codec), (state,), ["state"], ["values", "seconds"], {"state": {0: count}})
        write("distance", Distance(ear), (torch.zeros(16, *audio.shape[1:]), audio), ["sounds", "target"], ["db"], {"sounds": {0: count}, "target": None})

    spec = {
        "model": config["model"], "synth": "SynthV4", "schema_digest": saved["schema_digest"], "trained_steps": saved["step"], "engine_commit": manifest["git_commit"],
        "opset": OPSET, "tested_onnxruntime": onnxruntime.__version__, "files": files, "params": codec.ids,
        "state": [{"name": name, "start": at.start, "size": at.stop - at.start} for name, at in zip(codec.tokens, codec.slices)],
        "note": {"range": manifest["note_range"], "unknown": 60},
        "audio": {"sample_rate": manifest["sample_rate"], "channels": config["channels"], "samples": manifest["clip_samples"], "dtype": "float32",
                  "prepare": ["44100 Hz'e çevir", "mono: iki kanalın ortalaması" if config["channels"] == 1 else "stereo: mono ses iki kanala kopyalanır",
                              "sesin başlangıcını 0. örneğe hizala", "4 saniyeye kes veya sonuna sıfır ekle", "tepeyi -1 dBFS'e getir"],
                  "peak_dbfs": manifest["peak_dbfs"]},
        "mel": {**config["mel_settings"], "inside": "encoder.onnx" if config["model"] == "flow" else "regression.onnx"}}
    if config["model"] == "flow":
        spec.update(steps=config["sample_steps"], guidance=config["guidance"], times=schedule(config["sample_steps"]).tolist(),
                    loop="x = N(0,1); her adımda: v = nothing + guidance * (summary - nothing) hızları, x += (t[k+1] - t[k]) * v; sonra decode")
    (out / "model.json").write_text(json.dumps(spec, indent=1, ensure_ascii=False), encoding="utf-8")
    return config, codec, ear, model, spec


def compare(run, out, audio, note, overrides=None, say=print, count=16):
    """Aynı ses ve aynı gürültü: PyTorch ile ONNX Runtime arasındaki en büyük farklar ve CPU süresi."""
    config, codec, ear, model, spec = export(run, out, overrides, say)
    result, x, n = {}, torch.from_numpy(audio), torch.from_numpy(note)
    with torch.inference_mode():
        if config["model"] == "regression":
            want = codec.decode(model(ear(x), n))
            s = session(Path(out) / "regression.onnx")
            run_it = lambda: s.run(None, {"audio": audio, "note": note})
            got = run_it()
        else:
            summary = model.encoder(ear(x), n)
            noise = torch.randn(count, codec.size, generator=torch.Generator().manual_seed(0))
            run_it = search(out, audio, note, noise.numpy(), spec)
            first = session(Path(out) / "encoder.onnx").run(None, {"audio": audio, "note": note})
            step = session(Path(out) / "flow_step.onnx").run(None, {"state": noise.numpy(), "time": np.array([0.4], np.float32), "summary": first[0]})[0]
            result["summary"] = float(np.abs(first[0] - summary.numpy()).max())
            result["nothing"] = float(np.abs(first[1] - model.nothing.expand_as(summary).numpy()).max())
            result["one_step"] = float(np.abs(step - model.velocity(noise, torch.full((count,), 0.4), summary.expand(count, -1, -1)).numpy()).max())
            state = integrate(model.guided(summary.expand(count, -1, -1), config["guidance"]), noise, torch.tensor(spec["times"]))
            want, got = codec.decode(state), run_it()
            result["state"] = float(np.abs(got[0] - state.numpy()).max())
            got = got[1:]
            sounds = noise[:3, None].repeat(1, x.shape[1], x.shape[2] // codec.size + 1)[..., :x.shape[2]] * torch.tensor([0.3, 0.01, 0])[:, None, None]
            db = session(Path(out) / "distance.onnx").run(None, {"sounds": sounds.numpy(), "target": audio})[0]
            result["distance"] = float(np.abs(db - sound_distance(sounds, x.expand(3, -1, -1), ear.mel)[1]).max())
    span = np.array([p["max"] - p["min"] for p in codec.params])
    result["values"] = float((np.abs(got[0] - want[0].numpy()) / span).max())  # parametre aralığına oranla
    result["seconds"] = float(np.abs(got[1] - want[1].numpy()).max())
    times = []
    for _ in range(3):
        start = time.perf_counter()
        run_it()
        times.append(time.perf_counter() - start)
    result["cpu_seconds"] = sorted(times)[1]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--run", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("settings", nargs="*", help="guidance=, sample_steps=")
    args = parser.parse_intermixed_args()
    asked = {item.partition("=")[0] for item in args.settings}
    if asked - {"guidance", "sample_steps"}:
        sys.exit("aktarmada yalnizca guidance ve sample_steps degisir")
    changed = load_config(args.settings)
    saved = torch.load(Path(args.run) / "best.pt", map_location="cpu", weights_only=True)
    seconds = np.arange(saved["manifest"]["clip_samples"]) / saved["manifest"]["sample_rate"]
    tone = (0.89 * np.sin(2 * np.pi * 220 * seconds) * np.exp(-seconds)).astype(np.float32)
    result = compare(args.run, args.out, np.tile(tone, (1, saved["config"]["channels"], 1)), np.array([57]), {k: changed[k] for k in asked})
    for name, value in result.items():
        print(f"{name:12} {value:.3g}")
    limit = {"values": 1e-3, "seconds": 1e-3, "distance": 1e-3}
    bad = [k for k, v in limit.items() if result.get(k, 0) > v]
    if bad:
        sys.exit(f"ONNX, PyTorch ile eslesmiyor: {bad}")
