"""Flow matching: gürültüden (t=0) parametrelere (t=1) düz yol, hız tahmini. Yöntem: arXiv 2506.07199, kod bu projeye ait."""
import math

import torch
from torch import nn

from model import Attention, feed_forward


def schedule(steps):
    return torch.linspace(0, 1, steps + 1)


def integrate(velocity, x, times):
    """Euler adımları. Plugin'deki döngü de bunun aynısıdır."""
    for now, after in zip(times[:-1], times[1:]):
        x = x + (after - now) * velocity(x, now)
    return x


class FlowBlock(nn.Module):
    """Öz dikkat, sese dikkat ve ileri besleme; üçü de zamanla ölçeklenir (AdaLN-zero)."""

    def __init__(self, width, heads, source):
        super().__init__()
        self.norms = nn.ModuleList(nn.LayerNorm(width, elementwise_affine=False) for _ in range(3))
        self.itself, self.sound, self.feed = Attention(width, heads), Attention(width, heads, source), feed_forward(width)
        self.scales = nn.Linear(width, 9 * width)
        nn.init.zeros_(self.scales.weight)
        nn.init.zeros_(self.scales.bias)

    def forward(self, x, summary, time):
        s = self.scales(time)[:, None].chunk(9, -1)
        layers = (self.itself, lambda y: self.sound(y, summary), self.feed)
        for k, (norm, layer) in enumerate(zip(self.norms, layers)):
            shift, scale, gate = s[3 * k:3 * k + 3]
            x = x + gate * layer(norm(x) * (1 + scale) + shift)
        return x


class Flow(nn.Module):
    def __init__(self, encoder, source, codec, width, depth, heads, drop):
        super().__init__()
        self.encoder, self.slices, self.size, self.drop = encoder, codec.slices, codec.size, drop
        self.nothing = nn.Parameter(0.02 * torch.randn(1, 1, source))  # koşulsuz özet
        # Her parametre bir token: kendi giriş ve çıkış matrisi, tek büyük matrisin satırları olarak.
        owner = torch.cat([torch.full((at.stop - at.start,), i) for i, at in enumerate(codec.slices)])
        self.register_buffer("owner", owner, persistent=False)
        self.register_buffer("weight", 1 / (torch.bincount(owner)[owner] * len(codec.slices)).float(), persistent=False)
        self.enter = nn.Parameter(torch.randn(codec.size, width) / math.sqrt(width))
        self.name = nn.Parameter(0.02 * torch.randn(len(codec.slices), width))
        self.leave = nn.Parameter(torch.zeros(codec.size, width))
        self.bias = nn.Parameter(torch.zeros(codec.size))
        self.time = nn.Sequential(nn.Linear(width, width), nn.SiLU(), nn.Linear(width, width), nn.SiLU())
        self.register_buffer("waves", 2 * math.pi * torch.exp(torch.linspace(0, math.log(1000), width // 2)), persistent=False)
        self.blocks = nn.ModuleList(FlowBlock(width, heads, source) for _ in range(depth))
        self.norm = nn.LayerNorm(width, elementwise_affine=False)
        self.last = nn.Linear(width, 2 * width)
        nn.init.zeros_(self.last.weight)
        nn.init.zeros_(self.last.bias)

    def velocity(self, x, time, summary):
        """x [aday, size], time [aday], summary [aday, token, source] -> hız [aday, size]."""
        angle = time[:, None] * self.waves
        time = self.time(torch.cat([angle.sin(), angle.cos()], 1))
        tokens = torch.stack([x[:, at] @ self.enter[at] for at in self.slices], 1) + self.name
        for block in self.blocks:
            tokens = block(tokens, summary, time)
        shift, scale = self.last(time)[:, None].chunk(2, -1)
        tokens = self.norm(tokens) * (1 + scale) + shift
        return (tokens[:, self.owner] * self.leave).sum(-1) + self.bias

    def draw(self, count, rng):
        return {"noise": torch.randn(count, self.size, generator=rng), "time": torch.rand(count, generator=rng),
                "dropped": torch.rand(count, generator=rng) < self.drop}

    def loss(self, batch, noise, time, dropped):
        summary = torch.where(dropped[:, None, None], self.nothing, self.encoder(batch["source"], batch["note"]))
        goal, at = batch["state"], time[:, None]
        guess = self.velocity((1 - at) * noise + at * goal, time, summary).float()
        return ((guess - (goal - noise)).square() * self.weight).sum(1).mean()

    def guided(self, summary, guidance):
        """Tek bir sesin veya ses grubunun özetiyle, rehberli hız fonksiyonu."""
        both = torch.cat([summary, self.nothing.expand_as(summary)])

        def velocity(x, time):
            with_sound, without = self.velocity(torch.cat([x, x]), time.expand(2 * len(x)), both).float().chunk(2)
            return without + guidance * (with_sound - without)
        return velocity

    def sample(self, source, note, count, rng, steps, guidance):
        """Her ses için `count` aday: [aday, klip, size]."""
        summary = self.encoder(source, note).repeat(count, 1, 1)
        noise = torch.randn(len(summary), self.size, generator=rng).to(source.device)
        return integrate(self.guided(summary, guidance), noise, schedule(steps).to(source.device)).unflatten(0, (count, len(note)))
