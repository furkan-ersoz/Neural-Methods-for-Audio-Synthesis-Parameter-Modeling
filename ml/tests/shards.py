"""DataGen parça boyunu dışarıdan aldırmaz; küçük parçalı bir set, tek parçalı setin bölünmesiyle elde edilir."""
import json

import numpy as np


def sharded(source, target, per_shard=15):
    manifest = json.loads((source / "manifest.json").read_text())
    clips = manifest["clips"]
    target.mkdir()
    labels = np.fromfile(source / "labels-00000.bin", np.dtype([("seed", "<u8"), ("note_seed", "<u4"), ("rejected", "<u4"), ("rest", f"V{manifest['label_bytes'] - 16}")]))
    audio, rejects = (source / "audio-00000.bin").read_bytes(), (source / "rejects-00000.bin").read_bytes()
    one, at = len(audio) // clips, 0
    for shard, first in enumerate(range(0, clips, per_shard)):
        part = labels[first:first + per_shard]
        size = int(part["rejected"].sum()) * manifest["reject_bytes"]
        (target / f"labels-{shard:05d}.bin").write_bytes(part.tobytes())
        (target / f"audio-{shard:05d}.bin").write_bytes(audio[first * one:(first + len(part)) * one])
        (target / f"rejects-{shard:05d}.bin").write_bytes(rejects[at:at + size])
        at += size
    manifest.update(clips_per_shard=per_shard, shards=shard + 1)
    (target / "manifest.json").write_text(json.dumps(manifest))
    return target
