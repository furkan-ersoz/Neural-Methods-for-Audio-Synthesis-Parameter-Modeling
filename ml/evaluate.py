"""Eğitilmiş modeli gerçek motorda ölçer, tek sayfalık rapor ve dinleme örnekleri yazar.

    python ml/evaluate.py --run /calisma/flow --test /veri/test [--clips 1000] [guidance=2 sample_steps=32]
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
import torch

from config import load_config, pick_device
from data import Clips, check_seeds, mel_folder, read_audio
from metrics import parameter_scores, sound_distance, to_audio
from render import render
from report import write_report
from train import load_run

CANDIDATES, CHUNK, SILENT = 16, 32, -50


class Judge:
    """Test kliplerini tutar; patch'leri çalıp hedefle karşılaştırır."""

    def __init__(self, test, ear, device):
        self.labels, self.channels, self.log_mel, self.device = test.labels, test.data.channels if not test.data.mono else 1, ear.mel, device
        self.target = np.stack([np.round(read_audio(test.data, i) * 32768).astype(np.int16) for i in range(len(test))])
        self.other_seed = self.labels["note_seed"] ^ 0x5BD1E995  # plugin hedefin noise dizisini bilemez

    def distance(self, sounds, rows):
        return sound_distance(to_audio(sounds, self.device), to_audio(self.target[rows], self.device), self.log_mel)

    def play(self, values, seconds, note, seed=None):
        parts = []
        for rows in np.array_split(np.arange(len(note)), max(1, len(note) // CHUNK)):
            sound, _, level = render(values[rows], note[rows], seconds[rows], (self.other_seed if seed is None else seed)[rows], self.channels)
            parts.append((*self.distance(sound, rows), level < SILENT))
        return dict(zip(("spectral", "mel", "silent"), map(np.concatenate, zip(*parts))))


def heard_note(labels, codec):
    """Plugin'deki duruma benzer: duyulan perde (nota + A Coarse), 24-84 aralığına oktavla getirilmiş."""
    note = labels["note"] + labels["values"][:, codec.index["osc_a_coarse"]].astype(int)
    return np.where(note < 24, note + 12 * np.ceil((24 - note) / 12), np.where(note > 84, note - 12 * np.ceil((note - 84) / 12), note)).astype(np.int64)


def mean_patch(train):
    state, active = train.state.double(), train.active.double()
    weight = torch.stack([active[:, i] for i, at in enumerate(train.codec.slices) for _ in range(at.stop - at.start)], 1)
    return tuple(x.numpy().astype(np.float32) for x in train.codec.decode((state * weight).sum(0, keepdim=True) / weight.sum(0).clamp_min(1)))


@torch.inference_mode()
def nearest(train, features, ear, device):
    """Her test klibi için mel uzayında (Öklid) en yakın eğitim klibi."""
    goal = features.flatten(1)
    best, who = torch.full((len(goal),), torch.inf, device=device), torch.zeros(len(goal), dtype=torch.long, device=device)
    for rows in np.array_split(np.arange(len(train)), max(1, len(train) // 256)):
        have = ear(train.batch(rows)["source"].to(device)).flatten(1)
        gap = goal.square().sum(1)[:, None] - 2 * goal @ have.T + have.square().sum(1)[None]
        value, at = gap.min(1)
        who = torch.where(value < best, torch.as_tensor(rows, device=device)[at], who)
        best = torch.minimum(best, value)
    return who.cpu().numpy()


@torch.inference_mode()
def guess(model, config, features, note, count, seed):
    """Aday durumlar [aday, klip, boyut]; regresyonun tek cevabı var."""
    note = torch.as_tensor(note, device=features.device)
    parts = []
    for k, rows in enumerate(torch.arange(len(note)).split(CHUNK)):
        rows = rows.to(features.device)
        if config["model"] == "regression":
            parts.append(model.predict(features[rows], note[rows])[None])
        else:
            rng = torch.Generator().manual_seed(seed * 1000003 + k)
            parts.append(model.sample(features[rows], note[rows], count, rng, config["sample_steps"], config["guidance"]))
    return torch.cat(parts, 1).cpu()


def evaluate(run, test_folder, device, clips=None, overrides=None, train_folder=None, checkpoint="best", say=print):
    config, saved, ear, model = load_run(run, device, f"{checkpoint}.pt")
    config = {**config, **(overrides or {})}
    ready = lambda folder: mel_folder(folder).exists()
    train_folder = train_folder or config["train"]
    train = Clips(train_folder, config["channels"], config["mel_settings"], ready(train_folder), config["limit"])
    test = Clips(test_folder, config["channels"], config["mel_settings"], ready(test_folder))
    memorised = Path(train_folder).resolve() == Path(test_folder).resolve()  # ezber testi: modelin gördüğü klipler
    if not memorised:
        check_seeds(train, test)
    test.labels = test.labels[:min(clips or len(test), len(train))] if memorised else test.labels[:clips]
    labels, codec, note = test.labels, test.codec, test.labels["note"].astype(np.int64)
    judge = Judge(test, ear, device)

    same = judge.play(labels["values"], labels["duration"], note, seed=labels["note_seed"])
    if same["mel"].max() > 1:  # farklı işlemcide yuvarlama farkı olabilir, farklı motorda olamaz
        raise RuntimeError(f"motor bu seti ureten motorla ayni degil: ayni etiket {same['mel'].max():.1f} dB farkli caliyor")
    say(f"motor kontrolu: ayni etiket en cok {same['mel'].max():.4f} dB farkli")

    with torch.inference_mode():
        features = torch.cat([ear(test.batch(rows)["source"].to(device)) for rows in np.array_split(np.arange(len(labels)), max(1, len(labels) // 64))])
    sounds, scores = {}, {}
    sounds["doğru etiket, başka nota seed'i"] = judge.play(labels["values"], labels["duration"], note)
    heard = heard_note(labels, codec)
    for condition, given in (("gerçek nota", note), ("duyulan perde", heard)):
        states = guess(model, config, features, given, CANDIDATES, seed=1)
        decoded = [tuple(x.numpy() for x in codec.decode(s)) for s in states]
        played = [judge.play(v, s, given) for v, s in decoded]
        rows = np.arange(len(labels))
        answers = {"regresyon" if len(states) == 1 else "flow, 1 aday": np.zeros(len(labels), int)}
        if len(states) > 1:  # seçim yalnızca hedef sese bakar
            answers[f"flow, {len(states)} adaydan en yakını"] = np.argmin([p["mel"] for p in played], 0)
        for name, pick in answers.items():
            choose = lambda parts: np.stack(parts)[pick, rows]
            sounds[f"{name} ({condition})"] = result = {k: choose([p[k] for p in played]) for k in played[0]}
            if condition == "gerçek nota":
                final = choose([v for v, _ in decoded]), choose([s for _, s in decoded]), result["mel"]
                scores[name] = parameter_scores(codec, *final[:2], labels)
        say(f"{condition} olculdu")

    if not memorised:
        who = nearest(train, features, ear, device)
        neighbour = [judge.distance(np.stack([np.round(read_audio(train.data, i) * 32768).astype(np.int16) for i in who[rows]]), rows)
                     for rows in np.array_split(np.arange(len(labels)), max(1, len(labels) // CHUNK))]
        spectral, mel = (np.concatenate(x) for x in zip(*neighbour))
        sounds["en yakın eğitim klibi (mel)"] = {"spectral": spectral, "mel": mel, "silent": np.zeros(len(labels), bool)}
    values, seconds = mean_patch(train)
    sounds["ortalama patch"] = judge.play(np.repeat(values, len(labels), 0), np.repeat(seconds, len(labels)), note)
    random = train.labels[np.random.default_rng(0).integers(0, len(train), len(labels))]
    sounds["rastgele patch"] = judge.play(random["values"], random["duration"], note)

    summary = {"run": str(run), "test": str(test_folder), "clips": len(labels), "train_clips": len(train), "step": saved["step"], "model": config["model"], "memorised": memorised,
               "sample_steps": config["sample_steps"], "guidance": config["guidance"],
               "sound": {k: {"spectral": float(v["spectral"].mean()), "mel": float(v["mel"].mean()), "mel_median": float(np.median(v["mel"])), "silent": int(v["silent"].sum())} for k, v in sounds.items()},
               "parameters": {k: {"numbers": n, "choices": c} for k, (n, c) in scores.items()}}
    folder = Path(run) / f"rapor-{Path(test_folder).name}"
    folder.mkdir(exist_ok=True)
    (folder / "results.json").write_text(json.dumps(summary, indent=1, ensure_ascii=False))
    values, seconds, mel = final
    again = lambda rows: render(values[rows], note[rows], seconds[rows], judge.other_seed[rows], judge.channels)[0]
    write_report(folder, summary, mel, judge.target, again, note, test.manifest["sample_rate"])
    say(f"rapor: {folder / 'rapor.html'}")
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--run", required=True)
    parser.add_argument("--test", required=True)
    parser.add_argument("--train", help="egitim seti tasindiysa yeni yeri")
    parser.add_argument("--clips", type=int)
    parser.add_argument("--checkpoint", choices=("best", "last"), default="best")
    parser.add_argument("--device")
    parser.add_argument("settings", nargs="*", help="guidance=, sample_steps=")
    args = parser.parse_intermixed_args()
    asked = {item.partition("=")[0] for item in args.settings}
    if asked - {"guidance", "sample_steps"}:
        sys.exit("olcumde yalnizca guidance ve sample_steps degisir")
    changed = load_config(args.settings)
    result = evaluate(args.run, args.test, pick_device(args.device), args.clips, {k: changed[k] for k in asked}, args.train, args.checkpoint)
    for name, r in result["sound"].items():
        print(f"{name:46} {r['mel']:6.2f} dB  {r['spectral']:6.3f}")
