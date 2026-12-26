import numpy as np
import torch

from codec import GATES, to_knob

WINDOWS = (4096, 2048, 1024, 512, 256)


def to_audio(pcm, device):
    return torch.from_numpy(np.asarray(pcm)).to(device).float() / 32768


def sound_distance(guess, target, log_mel):
    """Tahmin ve hedef ses [klip, kanal, örnek] -> (çok çözünürlüklü spektral uzaklık, log-mel farkı dB), klip başına."""
    mel = (log_mel(guess) - log_mel(target)).abs().mean((1, 2, 3))
    total = 0
    for n in WINDOWS:
        window = torch.hann_window(n, device=guess.device)
        a, b = (torch.stft(x.flatten(0, 1), n, n // 4, window=window / window.sum(), return_complex=True).abs().unflatten(0, x.shape[:2]) for x in (guess, target))
        converge = (a - b).square().sum((1, 2, 3)).sqrt() / b.square().sum((1, 2, 3)).sqrt().clamp_min(1e-8)
        total = total + converge + ((a + 1e-5).log() - (b + 1e-5).log()).abs().mean((1, 2, 3))  # -100 dBFS altı duyulmaz
    return (total / len(WINDOWS)).cpu().numpy(), mel.cpu().numpy()


def r2(guess, true):
    spread = np.square(true - true.mean()).sum() if len(true) else 0
    return float(1 - np.square(guess - true).sum() / spread) if spread > 0 else None


def parameter_scores(codec, values, seconds, labels):
    """Yalnızca duyulan parametreler sayılır. Sürekliler 0-1 knob biriminde."""
    active = codec.encode(labels)[1]
    numbers, choices = {}, {}
    alone = (labels["values"][:, codec.index["osc_b_level"]] == -60) & (labels["values"][:, codec.index["noise_level"]] == -60)

    def number(name, guess, true):
        numbers[name] = {"r2": r2(guess, true), "mae": float(np.abs(guess - true).mean()) if len(true) else None, "count": len(true)}

    def choice(name, guess, true):
        kinds = np.unique(true)
        choices[name] = {"accuracy": float((guess == true).mean()) if len(true) else None, "count": len(true),
                         "balanced": float(np.mean([(guess[true == k] == k).mean() for k in kinds])) if len(true) else None}

    for i, p in enumerate(codec.params):
        rows = active[:, i]
        guess, true = values[rows, i], labels["values"][rows, i]
        if codec.classes[i]:
            choice(p["id"], guess, true)
        elif p["id"] == "osc_a_level":  # A tek başınaysa klibin tepesi eşitlendiği için seviyesi sesten okunamaz
            for name, part in (("osc_a_level", ~alone), ("osc_a_level (A yalnız)", alone)):
                number(name, to_knob(p, values[part, i]), to_knob(p, labels["values"][part, i]))
        else:
            number(p["id"], to_knob(p, guess), to_knob(p, true))
    number("duration", *((x - codec.shortest) / (codec.longest - codec.shortest) for x in (seconds, labels["duration"])))
    for module, gate in GATES.items():
        i = codec.index[gate]
        choice(f"{module}_on", values[:, i] != codec.params[i]["default"], labels["values"][:, i] != codec.params[i]["default"])
    return numbers, choices
