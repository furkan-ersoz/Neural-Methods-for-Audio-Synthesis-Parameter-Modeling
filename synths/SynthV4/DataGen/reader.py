"""SynthV4DataGen setlerini okur.

    data = Dataset("/veri/set")
    audio, label = data[12]            # float32 [kanal, örnek], -1..1 arası; label["note"], label["values"] ...
    data = Dataset("/veri/stereo", mono=True)   # stereo setin mono karışımı
"""
import hashlib
import json
from pathlib import Path

import numpy as np

SCHEMA = Path(__file__).resolve().parent.parent / "schema" / "synth_v4.json"


def schema_digest(path=SCHEMA):
    schema = json.loads(Path(path).read_text(encoding="utf-8"))
    return hashlib.sha256(json.dumps(schema, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def _dtype(fields, size):
    dtype = np.dtype([(name, kind, (count,)) if count > 1 else (name, kind) for name, kind, count in fields])
    if dtype.itemsize != size:
        raise ValueError(f"kayit boyu {dtype.itemsize}, manifest {size} diyor")
    return dtype


class Dataset:
    def __init__(self, folder, mono=False, schema=SCHEMA):
        self.folder = Path(folder)
        self.manifest = m = json.loads((self.folder / "manifest.json").read_text(encoding="utf-8"))
        if m.get("format") != "ssv4-dataset" or m.get("format_version") != 1:
            raise ValueError(f"{folder}: bilinmeyen veri seti bicimi")
        if m["schema_digest"] != schema_digest(schema):
            raise ValueError(f"{folder}: set baska bir parametre semasiyla uretilmis")
        self.params = [p["id"] for p in m["params"]]
        self.choice_params = [p["id"] for p in m["params"] if "choices" in p]
        self.channels, self.samples, self.per_shard = m["channels"], m["clip_samples"], m["clips_per_shard"]
        self.mono = mono
        label, reject = _dtype(m["label_fields"], m["label_bytes"]), _dtype(m["reject_fields"], m["reject_bytes"])

        self._audio, labels, rejects = [], [], []
        for i in range(m["shards"]):
            count = min(self.per_shard, m["clips"] - i * self.per_shard)
            audio, labelled, rejected = (self.folder / f"{kind}-{i:05d}.bin" for kind in ("audio", "labels", "rejects"))
            for path, size in ((audio, count * self.channels * self.samples * 2), (labelled, count * label.itemsize)):
                if not path.exists() or path.stat().st_size != size:
                    raise ValueError(f"{path}: eksik veya yarim, uretim bitmemis")
            self._audio.append(np.memmap(audio, "<i2", "r", shape=(count, self.channels, self.samples)))
            labels.append(np.fromfile(labelled, label))
            rejects.append(np.fromfile(rejected, reject))
        self.labels, self.rejects = np.concatenate(labels), np.concatenate(rejects)
        if len(self.rejects) != self.labels["rejected"].sum():
            raise ValueError(f"{folder}: elenen aday sayisi etiketlerle uyusmuyor")
        counts = np.bincount(self.rejects["cause"], minlength=len(m["reject_causes"]))
        if len(counts) != len(m["reject_causes"]):
            raise ValueError(f"{folder}: bilinmeyen eleme nedeni")
        self.reject_counts = dict(zip(m["reject_causes"], counts.tolist()))

    def __len__(self):
        return len(self.labels)

    def raw(self, i):
        """int16 [kanal, örnek], diskteki haliyle."""
        i = range(len(self))[i]
        return self._audio[i // self.per_shard][i % self.per_shard]

    def __getitem__(self, i):
        audio = np.asarray(self.raw(i), np.float32) / self.manifest["full_scale"]
        return audio.mean(0, keepdims=True) if self.mono else audio, self.labels[i]
