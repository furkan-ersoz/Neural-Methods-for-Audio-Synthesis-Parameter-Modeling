"""Etiket <-> model. Modelin durum vektörü: her parametre, nota süresi ve kapanabilen modüllerin açık/kapalı bilgisi."""
import json

import numpy as np
import torch

# Kapanabilen modül -> onu kapatan parametre. Kapalı değer şemadaki varsayılan.
GATES = {"osc_b": "osc_b_level", "noise": "noise_level", "env2": "env2_amount", "lfo1": "lfo1_amount",
         "lfo2": "lfo2_amount", "delay": "delay_mix", "reverb": "reverb_mix"}


def _params(schema):
    for module in schema["modules"]:
        for p in module["params"]:
            p = {**p, "module": module["id"]}
            if "enum" in p:
                p["choices"] = [key for key, _ in schema["enums"][p["enum"]]]
                p.update(curve="choice", min=0, max=len(p["choices"]) - 1, default=p["choices"].index(p["default"]))
            yield p


def to_knob(p, value):
    if p["curve"] == "log":
        return np.log(value / p["min"]) / np.log(p["max"] / p["min"])
    if p["curve"] == "signed_square":
        return 0.5 + 0.5 * np.sign(value) * np.sqrt(np.abs(value) / p["max"])
    x = (value - p["min"]) / (p["max"] - p["min"])
    return np.sqrt(x) if p["curve"] == "square" else x


def to_value(p, knob):
    low, high = p["min"], p["max"]
    if p["curve"] == "log":
        return low * (high / low) ** knob
    if p["curve"] == "signed_square":
        x = 2 * knob - 1
        return high * x * x.abs()
    return low + (high - low) * (knob * knob if p["curve"] == "square" else knob)


class Codec:
    def __init__(self, schema, note_seconds):
        self.params = list(_params(json.loads(schema) if isinstance(schema, str) else schema))
        self.ids = [p["id"] for p in self.params]
        self.index = {name: i for i, name in enumerate(self.ids)}
        self.shortest, self.longest = note_seconds
        for gate in GATES.values():
            p = self.params[self.index[gate]]
            assert p["default"] == (p["min"] if p.get("off_at_min") else 0), f"{gate}: varsayilan deger kapali degil"
        # Bir token bir parametredir: sürekli olan 1, seçim olan sınıf sayısı kadar yer tutar.
        self.tokens = self.ids + ["duration"] + [f"{module}_on" for module in GATES]
        self.classes = [self._classes(p) for p in self.params] + [0] * (1 + len(GATES))
        ends = np.cumsum([max(n, 1) for n in self.classes]).tolist()
        self.slices = [slice(a, b) for a, b in zip([0] + ends, ends)]
        self.size = ends[-1]

    @staticmethod
    def _classes(p):
        return int(p["max"] - p["min"]) + 1 if p["curve"] in ("choice", "integer") else 0

    def inert(self, values, note, duration):
        """Motor kodundaki kurallara göre sesi hiç değiştirmeyen parametreler, [klip, parametre]."""
        v = {name: values[:, i] for i, name in enumerate(self.ids)}
        option = lambda name, key: v[name] == self.params[self.index[name]]["choices"].index(key)
        off = {module: v[gate] == self.params[self.index[gate]]["default"] for module, gate in GATES.items()}
        fm = option("osc_a_warp_type", "fm")  # A'nın FM'i B'yi level'ından önce alır
        rules = {}
        for p in self.params:
            if p["module"] in off and p["id"] != GATES[p["module"]]:
                rules[p["id"]] = off[p["module"]] & ~fm if p["module"] == "osc_b" else off[p["module"]]
        rules["osc_b_unison"] = off["osc_b"]  # FM yalnızca ortadaki kopyayı kullanır
        rules["osc_a_warp_amt"] = option("osc_a_warp_type", "off")
        rules["osc_b_warp_amt"] = rules["osc_b_warp_amt"] | option("osc_b_warp_type", "off")
        for name in ("cutoff", "resonance", "drive", "keytrack"):
            rules[f"filter_{name}"] = option("filter_type", "off")
        rules["filter_keytrack"] = rules["filter_keytrack"] | (note == 60)
        for env in ("env1", "env2"):  # nota attack bitmeden bırakılırsa decay hiç başlamaz; 2 ms pay
            released = v[f"{env}_attack"] > 1000 * duration + 2
            for name in ("decay", "sustain"):
                rules[f"{env}_{name}"] = rules.get(f"{env}_{name}", False) | released
        mask = np.zeros(values.shape, bool)
        for name, rule in rules.items():
            mask[:, self.index[name]] = rule
        return mask

    def encode(self, labels):
        """(durum [klip, size], etkili [klip, token]). Etkisiz parametre varsayılan değerini alır."""
        values = labels["values"]
        inert = self.inert(values, labels["note"], labels["duration"])
        state = np.full((len(labels), self.size), -1, np.float32)
        active = np.ones((len(labels), len(self.tokens)), bool)
        rows = np.arange(len(labels))
        for i, p in enumerate(self.params):
            at = self.slices[i]
            if self.classes[i]:
                chosen = np.where(inert[:, i], p["default"], values[:, i]) - p["min"]
                state[rows, at.start + chosen.astype(int)] = 1
            else:
                state[:, at.start] = 2 * np.where(inert[:, i], to_knob(p, p["default"]), labels["knobs"][:, i]) - 1
            active[:, i] = ~inert[:, i]
        first = len(self.params)
        state[:, self.slices[first].start] = 2 * (labels["duration"] - self.shortest) / (self.longest - self.shortest) - 1
        for k, gate in enumerate(GATES.values()):
            i = self.index[gate]
            on = values[:, i] != self.params[i]["default"]
            state[:, self.slices[first + 1 + k].start] = np.where(on, 1, -1)
            active[:, i] = on  # kapalıyken bilgiyi açık/kapalı çıktısı taşır
        return state, active

    def decode(self, state):
        """Durum -> (47 gerçek değer [klip, parametre], nota süresi [klip]). ONNX'e de bu aktarılır."""
        first = len(self.params)
        on = {gate: state[:, self.slices[first + 1 + k].start] > 0 for k, gate in enumerate(GATES.values())}
        columns = []
        for i, p in enumerate(self.params):
            part = state[:, self.slices[i]]
            if self.classes[i]:
                columns.append(part.argmax(1).to(state.dtype) + p["min"])
                continue
            value = to_value(p, (part[:, 0].clamp(-1, 1) + 1) / 2)
            columns.append(torch.where(on[p["id"]], value, torch.full_like(value, p["default"])) if p["id"] in on else value)
        seconds = self.shortest + (self.longest - self.shortest) * (state[:, self.slices[first].start].clamp(-1, 1) + 1) / 2
        return torch.stack(columns, 1), seconds
