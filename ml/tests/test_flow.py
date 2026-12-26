import numpy as np
import torch

from config import load_config
from data import Dataset, make_codec
from flow import integrate, schedule
from train import make_model

CENTRES, SHARE, WIDTH = torch.tensor([[-1.5, 0.5], [1.0, -1.0]]), torch.tensor([0.3, 0.7]), 0.15


def exact_velocity(x, t):
    """İki tepeli bir dağılımın düz yoldaki gerçek hızı; formülü kapalı biçimde var."""
    spread = (1 - t) ** 2 + (t * WIDTH) ** 2
    gap = x[:, None] - t * CENTRES
    share = torch.softmax(SHARE.log() - gap.square().sum(-1) / (2 * spread), 1)[..., None]
    goal = CENTRES + t * WIDTH ** 2 / spread * gap
    noise = (1 - t) / spread * gap
    return (share * (goal - noise)).sum(1)


def check(x):
    first = (x[:, 0] < -0.25)
    assert abs(first.float().mean() - 0.3) < 0.03
    for part, centre in zip((x[first], x[~first]), CENTRES):
        assert (part.mean(0) - centre).abs().max() < 0.05 and (part.std(0) - WIDTH).abs().max() < 0.06


def test_sampler_reaches_the_known_distribution():
    noise = torch.randn(4000, 2, generator=torch.Generator().manual_seed(0))
    check(integrate(exact_velocity, noise, schedule(64)))


def test_loss_and_sampler_learn_the_known_distribution():
    """Aynı kayıp ve aynı örnekleyici, küçük bir ağla."""
    from flow import Flow

    class Two:
        slices, size = [slice(0, 1), slice(1, 2)], 2

    class Deaf(torch.nn.Module):
        def forward(self, source, note):
            return torch.zeros(len(note), 1, 8)
    torch.manual_seed(0)
    model, rng = Flow(Deaf(), 8, Two, 64, 2, 2, drop=0.1), torch.Generator().manual_seed(1)
    optimizer = torch.optim.AdamW(model.parameters(), 2e-3)
    schedule_lr = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, 1200)
    for _ in range(1200):
        which = torch.multinomial(SHARE, 512, True, generator=rng)
        goal = CENTRES[which] + WIDTH * torch.randn(512, 2, generator=rng)
        loss = model.loss({"source": goal, "note": which, "state": goal}, **model.draw(512, rng))
        loss.backward()
        optimizer.step()
        optimizer.zero_grad()
        schedule_lr.step()
    with torch.inference_mode():
        check(model.sample(torch.zeros(1, 1), torch.zeros(1), 4000, rng, 64, 1.0)[:, 0])


def test_every_parameter_weighs_the_same_and_size(make_set):
    manifest = Dataset(make_set(45)).manifest
    codec = make_codec(manifest)
    _, model = make_model(load_config(["model=flow"]), codec, manifest["clip_samples"])
    share = [model.weight[at].sum().item() for at in codec.slices]
    assert np.allclose(share, 1 / len(codec.tokens))
    assert 13e6 < sum(p.numel() for p in model.parameters()) < 17e6


def test_guidance_one_is_the_plain_model(make_set):
    codec = make_codec(Dataset(make_set(45)).manifest)
    torch.manual_seed(0)
    _, model = make_model(load_config(["model=flow", "encoder.width=32", "encoder.depth=1", "encoder.heads=2", "decoder.width=32", "decoder.depth=1", "decoder.heads=2"]), codec, 176400)
    torch.nn.init.normal_(model.leave)
    torch.nn.init.normal_(model.blocks[0].scales.weight)  # AdaLN sıfırdan başlar, eğitilmemiş model sesi duymaz
    x, summary = torch.randn(3, codec.size), torch.randn(3, 5, 32)
    plain = model.velocity(x, torch.full((3,), 0.3), summary)
    empty = model.velocity(x, torch.full((3,), 0.3), model.nothing.expand(3, 5, 32))
    assert torch.allclose(model.guided(summary, 1.0)(x, torch.tensor(0.3)), plain, atol=1e-5)
    assert torch.allclose(model.guided(summary, 3.0)(x, torch.tensor(0.3)), empty + 3 * (plain - empty), atol=1e-5)
    assert not torch.allclose(plain, empty, atol=1e-3)
