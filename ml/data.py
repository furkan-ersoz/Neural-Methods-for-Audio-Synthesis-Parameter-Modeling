"""Eğitim, doğrulama ve test setleri. Diski yalnızca DataGen/reader.py okur."""
import hashlib
import json
import sys
import time
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import torch

sys.path.append(str(Path(__file__).resolve().parent.parent / "synths" / "SynthV4" / "DataGen"))
from reader import SCHEMA, Dataset  # noqa: E402

from codec import Codec  # noqa: E402


def open_set(folder, channels):
    data = Dataset(folder)
    if channels not in (1, data.channels):
        raise ValueError(f"{folder}: set {data.channels} kanalli, {channels} kanal okunamaz")
    data.mono = data.channels > channels
    return data


def read_audio(data, i):
    audio, _ = data[i]
    if data.mono:  # karışımın tepesi düşer; model her zaman aynı tepeyi görür
        audio = audio * (10 ** (data.manifest["peak_dbfs"] / 20) / max(np.abs(audio).max(), 1e-9))
    return audio


def make_codec(manifest):
    return Codec(SCHEMA.read_text(encoding="utf-8"), manifest["note_seconds"])


def check_seeds(*sets):
    seeds = [s.manifest["seed"] for s in sets]
    if len(set(seeds)) < len(seeds):
        raise ValueError(f"setlerin ana seed'leri ayni: {seeds}. Egitim, dogrulama ve test ayri seed ister")


def mel_folder(folder):
    return Path(str(folder).rstrip("/") + "-mel")


def mel_manifest(data, channels, mel):
    digest = hashlib.sha256(json.dumps(data.manifest, sort_keys=True).encode()).hexdigest()
    return {"data": digest, "channels": channels, "mel": mel, "shape": [channels, mel["bands"], data.samples // mel["hop"]], "dtype": "<f2"}


def mel_shards(folder, data, expected):
    path = mel_folder(folder)
    if not (path / "manifest.json").exists():
        raise ValueError(f"{path}: hazir mel yok, once prepare_mel.py calistir veya mel=live kullan")
    if json.loads((path / "manifest.json").read_text()) != expected:
        raise ValueError(f"{path}: baska bir mel ayariyla veya baska bir setten hazirlanmis")
    shards = []
    for i in range(data.manifest["shards"]):
        shape = (min(data.per_shard, len(data) - i * data.per_shard), *expected["shape"])
        file = path / f"mel-{i:05d}.bin"
        if not file.exists() or file.stat().st_size != 2 * int(np.prod(shape)):
            raise ValueError(f"{file}: eksik veya yarim, prepare_mel.py bitmemis")
        shards.append(np.memmap(file, "<f2", "r", shape=shape))
    return shards


class Clips:
    """Bir setin ilk `limit` klibi: model girdisi (hazır mel veya ses), nota, hedef durum."""

    def __init__(self, folder, channels, mel, cached, limit=None):
        self.data = open_set(folder, channels)
        self.manifest = self.data.manifest
        if limit and limit > len(self.data):
            raise ValueError(f"{folder}: {len(self.data)} klip var, {limit} istendi")
        self.labels = self.data.labels[:limit]
        self.codec = make_codec(self.manifest)
        state, active = self.codec.encode(self.labels)
        self.state, self.active = torch.from_numpy(state), torch.from_numpy(active)
        self.note = torch.from_numpy(self.labels["note"].astype(np.int64))
        self.shards = mel_shards(folder, self.data, mel_manifest(self.data, channels, mel)) if cached else None

    def __len__(self):
        return len(self.labels)

    def source(self, i):
        return self.shards[i // self.data.per_shard][i % self.data.per_shard] if self.shards else read_audio(self.data, i)

    def batch(self, rows):
        source = torch.from_numpy(np.stack([self.source(int(i)) for i in rows]))
        return {"source": source, "note": self.note[rows], "state": self.state[rows], "active": self.active[rows]}


def shuffled(count, batch, step, seed):
    """`step` numaralı grubun klipleri. Yalnızca seed ve adıma bağlı, bu yüzden kesilen eğitim aynı sırayla sürer."""
    at = np.arange(step * batch, (step + 1) * batch)
    order = {epoch: np.random.default_rng((seed, epoch)).permutation(count) for epoch in np.unique(at // count).tolist()}
    return np.array([order[i // count][i % count] for i in at.tolist()])


class Loader:
    """Grupları arka planda okur ve cihaza taşır. `waited`: tüketicinin diski beklediği saniye."""

    def __init__(self, clips, rows, device, workers):
        self.clips, self.rows, self.device, self.workers, self.waited = clips, iter(rows), device, workers, 0.0

    def _load(self, rows):
        batch = self.clips.batch(rows)
        return {k: v.pin_memory() for k, v in batch.items()} if self.device.type == "cuda" else batch

    def __iter__(self):
        with ThreadPoolExecutor(self.workers) as pool:
            ready = deque(pool.submit(self._load, r) for _, r in zip(range(2 * self.workers), self.rows))
            while ready:
                start = time.perf_counter()
                batch = ready.popleft().result()
                self.waited += time.perf_counter() - start
                for r in self.rows:
                    ready.append(pool.submit(self._load, r))
                    break
                yield {k: v.to(self.device, non_blocking=self.device.type == "cuda") for k, v in batch.items()}  # MPS sabitlenmemiş belleği beklemez, veri bozulur
