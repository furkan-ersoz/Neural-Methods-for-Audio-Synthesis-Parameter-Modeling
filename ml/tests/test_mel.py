import json

import librosa
import numpy as np
import pytest
import torch

from config import load_config
from data import Clips, check_seeds, mel_folder, open_set, read_audio, shuffled
from mel import LogMel
from prepare_mel import prepare
from shards import sharded

MEL = load_config()["mel_settings"]
CPU = torch.device("cpu")


def test_matches_librosa(make_set):
    data = open_set(make_set(45), 1)
    audio = np.stack([read_audio(data, i) for i in range(20)])
    ours = LogMel(**MEL)(torch.from_numpy(audio)).numpy()
    for i in range(20):
        power = librosa.feature.melspectrogram(y=audio[i, 0], sr=44100, n_fft=2048, hop_length=441, n_mels=128, fmin=30, fmax=20000)
        theirs = 10 * np.log10(np.maximum(power, 10 ** (MEL["floor_db"] / 10)))[:, :400]
        assert ours[i, 0].shape == (128, 400)
        assert np.abs(ours[i, 0] - theirs).max() < 0.02, i


@pytest.mark.parametrize("kind,channels", [("mono", 1), ("stereo", 1), ("stereo", 2)])
def test_cached_is_live_rounded(make_set, kind, channels):
    folder = make_set(45, seed=2 + channels, channels=kind)
    prepare(folder, channels, MEL, CPU, batch=16)
    cached, live = (Clips(folder, channels, MEL, cached=c) for c in (True, False))
    rows = np.array([0, 7, 19, 44])
    a, b = cached.batch(rows), live.batch(rows)
    assert a["source"].dtype == torch.float16 and a["source"].shape == (4, channels, 128, 400)
    assert (a["source"].float() - LogMel(**MEL)(b["source"])).abs().max() < 0.017  # float16 adımının yarısı
    assert torch.equal(a["state"], b["state"])
    peak = b["source"].abs().amax((1, 2))
    assert torch.allclose(peak, torch.full_like(peak, 10 ** (-1 / 20)), atol=1e-4)


def test_interrupted_run_continues_and_strangers_are_refused(make_set, tmp_path):


    folder = sharded(make_set(45, seed=9), tmp_path / "data")
    whole = sharded(make_set(45, seed=9), tmp_path / "whole")
    prepare(whole, 1, MEL, CPU, batch=4)
    seen = []

    def stop(line):
        seen.append(line)
        if len(seen) == 2:
            raise KeyboardInterrupt
    with pytest.raises(KeyboardInterrupt):
        prepare(folder, 1, MEL, CPU, batch=4, say=stop)
    out = mel_folder(folder)
    (out / "mel-00002.tmp").write_bytes(b"yarim")
    with pytest.raises(ValueError, match="bitmemis"):
        Clips(folder, 1, MEL, cached=True)
    before = (out / "mel-00000.bin").stat().st_mtime_ns
    rest = []
    prepare(folder, 1, MEL, CPU, batch=4, say=rest.append)
    assert len(rest) == 1 and (out / "mel-00000.bin").stat().st_mtime_ns == before
    for shard in sorted(mel_folder(whole).glob("mel-*.bin")):
        assert shard.read_bytes() == (out / shard.name).read_bytes()

    for other in ({**MEL, "hop": 512}, {**MEL, "floor_db": -80}):
        with pytest.raises(ValueError, match="baska"):
            Clips(folder, 1, other, cached=True)
        with pytest.raises(ValueError, match="baska"):
            prepare(folder, 1, other, CPU)
    manifest = json.loads((folder / "manifest.json").read_text())
    (folder / "manifest.json").write_text(json.dumps({**manifest, "seed": 77}))
    with pytest.raises(ValueError, match="baska"):
        Clips(folder, 1, MEL, cached=True)


def test_sets_and_order(make_set):
    mono = make_set(45)
    with pytest.raises(ValueError, match="kanal"):
        Clips(mono, 2, MEL, cached=False)
    with pytest.raises(ValueError, match="istendi"):
        Clips(mono, 1, MEL, cached=False, limit=46)
    assert len(Clips(mono, 1, MEL, cached=False, limit=10)) == 10
    with pytest.raises(ValueError, match="seed"):
        check_seeds(open_set(mono, 1), open_set(make_set(300), 1))
    seen = np.concatenate([shuffled(45, 10, step, seed=3) for step in range(9)])
    assert all(sorted(seen[k * 45:(k + 1) * 45]) == list(range(45)) for k in range(2))
    assert np.array_equal(shuffled(45, 10, 5, 3), seen[50:60]) and len(shuffled(4, 10, 0, 3)) == 10
