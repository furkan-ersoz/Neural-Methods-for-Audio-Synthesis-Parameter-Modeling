import numpy as np
import pytest

from data import Dataset
from render import render


@pytest.mark.parametrize("channels", ["mono", "stereo"])
def test_a_label_plays_the_same_clip(make_set, channels):
    data = Dataset(make_set(100, seed=3, channels=channels))
    labels = data.labels
    audio, gain, level = render(labels["values"], labels["note"], labels["duration"], labels["note_seed"], data.channels)
    assert all(np.array_equal(audio[i], data.raw(i)) for i in range(len(data)))
    assert np.array_equal(gain, labels["gain"]) and np.array_equal(level, labels["level"])


def test_silence_and_bad_jobs(make_set):
    labels = Dataset(make_set(100, seed=3)).labels[:1].copy()
    values = labels["values"].copy()
    values[:, [7, 15, 17]] = -60  # bütün kaynaklar kapalı
    audio, gain, level = render(values, labels["note"], labels["duration"], 1)
    assert not audio.any() and gain[0] == 1 and level[0] < -150
    with pytest.raises(RuntimeError, match="aralik disinda"):
        render(values, 200, 1.0, 1)
