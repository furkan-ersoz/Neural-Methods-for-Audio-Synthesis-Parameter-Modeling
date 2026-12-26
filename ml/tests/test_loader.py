import pytest
import torch

from config import load_config, pick_device
from data import Clips, Loader, shuffled


@pytest.mark.skipif(pick_device().type == "cpu", reason="GPU yok")
def test_batches_reach_the_gpu_unchanged(make_set):
    """Eğitimdeki gibi: GPU'nun kuyruğu dolu ve kimse beklemiyor. MPS'te non_blocking kopya burada bozuk veri verir."""
    device = pick_device()
    clips = Clips(make_set(45), 1, load_config()["mel_settings"], cached=False)
    rows = [shuffled(len(clips), 16, step, 0) for step in range(100)]
    total = lambda batch: torch.stack([batch["state"].sum(), batch["note"].float().sum(), batch["source"].square().sum()])
    busy, seen = torch.randn(1024, 1024, device=device), []
    for batch in Loader(clips, rows, device, workers=8):
        for _ in range(10):
            busy = torch.tanh(busy @ busy)
        seen.append(total(batch))
    true = torch.stack([total(clips.batch(r)) for r in rows])
    assert torch.allclose(torch.stack(seen).cpu(), true, rtol=1e-3)
