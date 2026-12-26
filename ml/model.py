import torch
import torch.nn.functional as F
from torch import nn


class Attention(nn.Module):
    def __init__(self, width, heads, source=None):
        super().__init__()
        self.heads = heads
        self.query, self.pair, self.out = nn.Linear(width, width), nn.Linear(source or width, 2 * width), nn.Linear(width, width)

    def forward(self, x, source=None):
        split = lambda y: y.unflatten(-1, (self.heads, -1)).transpose(1, 2)
        key, value = self.pair(x if source is None else source).chunk(2, -1)
        return self.out(F.scaled_dot_product_attention(split(self.query(x)), split(key), split(value)).transpose(1, 2).flatten(2))


def feed_forward(width):
    return nn.Sequential(nn.Linear(width, 4 * width), nn.GELU(), nn.Linear(4 * width, width))


class Block(nn.Module):
    def __init__(self, width, heads):
        super().__init__()
        self.norm1, self.norm2 = nn.LayerNorm(width), nn.LayerNorm(width)
        self.attention, self.feed = Attention(width, heads), feed_forward(width)

    def forward(self, x):
        x = x + self.attention(self.norm1(x))
        return x + self.feed(self.norm2(x))


class MelPatches(nn.Module):
    """Kodlayıcının girişi: mel -> [klip, token, width]. Ham dalga girişi de aynı çıktıyı verecek."""

    def __init__(self, shape, width, patch):
        super().__init__()
        channels, bands, frames = shape
        self.cut = nn.Conv2d(channels, width, patch, patch)
        self.band = nn.Parameter(0.02 * torch.randn(width, bands // patch, 1))
        self.time = nn.Parameter(0.02 * torch.randn(width, 1, frames // patch))
        self.count = (bands // patch) * (frames // patch)

    def forward(self, mel):
        return (self.cut(mel) + self.band + self.time).flatten(2).transpose(1, 2)


class Encoder(nn.Module):
    """Ses ve nota -> ses özeti [klip, 1 + token, width]. İlk token notadır."""

    def __init__(self, front, width, depth, heads):
        super().__init__()
        self.front, self.note = front, nn.Embedding(128, width)
        self.blocks = nn.ModuleList(Block(width, heads) for _ in range(depth))
        self.norm = nn.LayerNorm(width)

    def forward(self, source, note):
        x = torch.cat([self.note(note)[:, None], self.front(source)], 1)
        for block in self.blocks:
            x = block(x)
        return self.norm(x)


class Regression(nn.Module):
    """Özet -> durum: süreklide değer, seçimlerde ve açık/kapalıda logit."""

    def __init__(self, encoder, width, codec):
        super().__init__()
        self.encoder, self.head = encoder, nn.Linear(2 * width, codec.size)
        self.classes, self.slices = codec.classes, codec.slices
        self.numbers = codec.classes.index(0, len(codec.ids)) + 1  # bundan sonraki token'lar açık/kapalı

    def forward(self, source, note):
        summary = self.encoder(source, note)
        return self.head(torch.cat([summary[:, 0], summary[:, 1:].mean(1)], 1))

    def draw(self, count, rng):
        return {}

    def loss(self, batch):
        out = self(batch["source"], batch["note"]).float()
        losses = []
        for i, (at, classes) in enumerate(zip(self.slices, self.classes)):
            guess, goal = out[:, at], batch["state"][:, at]
            if classes:  # log(sınıf) ile bölünce her seçim 1'den başlar
                losses.append(F.cross_entropy(guess, goal.argmax(1), reduction="none") / torch.log(torch.tensor(float(classes))))
            elif i < self.numbers:
                losses.append((guess - goal)[:, 0].abs())
            else:
                losses.append(F.binary_cross_entropy_with_logits(guess[:, 0], (goal[:, 0] + 1) / 2, reduction="none"))
        active = batch["active"].float()
        return (torch.stack(losses, 1) * active).sum() / active.sum()

    def predict(self, source, note):
        return self(source, note).float()


def build(config, codec, shape):
    e = config["encoder"]
    encoder = Encoder(MelPatches(shape, e["width"], e["patch"]), e["width"], e["depth"], e["heads"])
    if config["model"] == "regression":
        return Regression(encoder, e["width"], codec)
    from flow import Flow
    return Flow(encoder, e["width"], codec, **config["decoder"], drop=config["drop_condition"])
