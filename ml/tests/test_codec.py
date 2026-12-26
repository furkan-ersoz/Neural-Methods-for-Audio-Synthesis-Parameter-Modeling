import json

import numpy as np
import torch

from codec import GATES
from data import SCHEMA, Dataset, make_codec
from render import render


def test_order_and_choices_match_the_schema(make_set):
    data = Dataset(make_set(300))
    codec = make_codec(data.manifest)
    schema = json.loads(SCHEMA.read_text())
    params = [p for m in schema["modules"] for p in m["params"]]
    assert codec.ids == [p["id"] for p in params] == data.params and len(codec.ids) == 47
    for p, manifest, classes in zip(params, data.manifest["params"], codec.classes):
        assert classes == (len(schema["enums"][p["enum"]]) if "enum" in p else 49 if p["curve"] == "integer" else 0)
        assert len(manifest.get("choices", [])) == (classes if "enum" in p else 0)
    assert codec.size == 203 and len(codec.tokens) == 47 + 1 + len(GATES)


def test_labels_come_back(make_set):
    labels = Dataset(make_set(300)).labels
    codec = make_codec(Dataset(make_set(300)).manifest)
    state, active = codec.encode(labels)
    values, seconds = (x.numpy() for x in codec.decode(torch.from_numpy(state)))
    inert = codec.inert(labels["values"], labels["note"], labels["duration"])
    for i, p in enumerate(codec.params):
        used = ~inert[:, i]
        assert used.sum() > 20, p["id"]
        got, want = values[used, i], labels["values"][used, i]
        if codec.classes[i]:
            assert np.array_equal(got, want), p["id"]
        else:
            assert np.abs(got - want).max() <= 2e-5 * (p["max"] - p["min"]), p["id"]
            if p["curve"] == "log":
                assert np.abs(got / want - 1).max() < 2e-5, p["id"]
        assert np.allclose(values[~used, i], p["default"], rtol=1e-5, atol=1e-5), p["id"]
    assert np.abs(seconds - labels["duration"]).max() < 1e-5
    for k, gate in enumerate(GATES.values()):  # kapalı modül tam kapalı değere döner ve regresyonda seviyesi kayba girmez
        i = codec.index[gate]
        closed = labels["values"][:, i] == codec.params[i]["default"]
        assert closed.any() and (values[closed, i] == codec.params[i]["default"]).all() and not active[closed, i].any() and active[~closed, i].all()
        nearly = torch.from_numpy(state[closed]).clone()
        nearly[:, codec.slices[i].start] += 0.1
        assert (codec.decode(nearly)[0][:, i] == codec.params[i]["default"]).all()


def test_inert_parameters_never_change_the_sound(make_set):
    rng = np.random.default_rng(0)
    data = Dataset(make_set(400, seed=11))
    labels, codec = data.labels, make_codec(data.manifest)
    inert = codec.inert(labels["values"], labels["note"], labels["duration"])
    fm_alone = (labels["values"][:, codec.index["osc_a_warp_type"]] == 4) & (labels["values"][:, codec.index["osc_b_level"]] == -60)
    assert fm_alone.sum() > 20 and inert[fm_alone][:, codec.index["osc_b_unison"]].all()
    assert not inert[fm_alone][:, [codec.index[f"osc_b_{x}"] for x in ("table", "position", "warp_type", "coarse", "fine")]].any()
    never = [codec.ids[i] for i in np.flatnonzero(~inert.any(0))]
    assert set(GATES.values()) <= set(never)

    values = labels["values"].copy()
    for i, p in enumerate(codec.params):
        n = inert[:, i].sum()
        new = rng.integers(p["min"], p["max"] + 1, n) if codec.classes[i] else rng.uniform(p["min"], p["max"], n)
        values[inert[:, i], i] = new
    audio, gain, _ = render(values, labels["note"], labels["duration"], labels["note_seed"])
    different = [i for i in range(len(labels)) if not np.array_equal(audio[i], data.raw(i)) or gain[i] != labels["gain"][i]]
    assert not different, [(i, bool(fm_alone[i]), [codec.ids[k] for k in np.flatnonzero(inert[i])]) for i in different[:5]]


def test_fm_modulator_settings_are_heard(make_set):  # istisna gerçekten var mı: B kapalı, A FM iken B'nin ayarları
    data = Dataset(make_set(400, seed=11))
    labels, codec = data.labels, make_codec(data.manifest)
    v = labels["values"]
    rows = np.flatnonzero((v[:, codec.index["osc_a_warp_type"]] == 4) & (v[:, codec.index["osc_b_level"]] == -60) & (v[:, codec.index["osc_a_warp_amt"]] > 20))
    for name, value in (("table", 5), ("position", 0), ("warp_type", 2), ("coarse", 7), ("fine", 30)):
        changed = v[rows].copy()
        changed[:, codec.index[f"osc_b_{name}"]] = value
        if name == "warp_type":
            changed[:, codec.index["osc_b_warp_amt"]] = 50
        audio, *_ = render(changed, labels["note"][rows], labels["duration"][rows], labels["note_seed"][rows])
        assert np.mean([not np.array_equal(a, data.raw(i)) for a, i in zip(audio, rows)]) > 0.9, name
