"""Log-mel. Hazırlama, eğitim, ölçüm ve ONNX yalnızca bu modülü kullanır."""
import numpy as np
import torch
from torch import nn


def _filters(sample_rate, n_fft, bands, low, high):  # Slaney ölçeği ve alan normu, librosa'nın varsayılanı
    knee, step = 1000 / (200 / 3), np.log(6.4) / 27
    to_mel = lambda hz: np.where(hz < 1000, hz / (200 / 3), knee + np.log(np.maximum(hz, 1) / 1000) / step)
    to_hz = lambda mel: np.where(mel < knee, mel * 200 / 3, 1000 * np.exp(step * (mel - knee)))
    edges = to_hz(np.linspace(to_mel(np.float64(low)), to_mel(np.float64(high)), bands + 2))
    bins = np.linspace(0, sample_rate / 2, n_fft // 2 + 1)
    up = (bins - edges[:-2, None]) / np.diff(edges)[:-1, None]
    down = (edges[2:, None] - bins) / np.diff(edges)[1:, None]
    return np.maximum(0, np.minimum(up, down)) * 2 / (edges[2:] - edges[:-2])[:, None]


class LogMel(nn.Module):
    def __init__(self, sample_rate, n_fft, hop, bands, low, high, floor_db):
        super().__init__()
        self.n_fft, self.hop, self.floor = n_fft, hop, 10 ** (floor_db / 10)
        self.register_buffer("window", torch.hann_window(n_fft), persistent=False)
        self.register_buffer("filters", torch.tensor(_filters(sample_rate, n_fft, bands, low, high), dtype=torch.float32), persistent=False)

    def forward(self, audio):
        """[klip, kanal, örnek] -> dB [klip, kanal, bant, kare]. Kare k, k * hop örneğinde ortalanır."""
        n, channels, samples = audio.shape
        spectrum = torch.stft(audio.reshape(-1, samples), self.n_fft, self.hop, window=self.window, center=True, pad_mode="constant", return_complex=True)
        power = torch.view_as_real(spectrum[..., :samples // self.hop]).square().sum(-1)
        return (10 * (self.filters @ power).clamp_min(self.floor).log10()).reshape(n, channels, self.filters.shape[0], -1)


class Ear(nn.Module):
    """Modelin girişi: ses veya hazır mel -> eğitim setinin istatistiğiyle ölçeklenmiş mel."""

    def __init__(self, settings, channels):
        super().__init__()
        self.mel = LogMel(**settings)
        self.register_buffer("mean", torch.zeros(channels, settings["bands"], 1))
        self.register_buffer("std", torch.ones(channels, settings["bands"], 1))

    def forward(self, source):
        return ((source.float() if source.ndim == 4 else self.mel(source)) - self.mean) / self.std

    @torch.no_grad()
    def fit(self, batches):
        count, total, squares = 0, 0, 0
        for source in batches:
            mel = (source.float() if source.ndim == 4 else self.mel(source)).cpu().double()
            count += mel.shape[0] * mel.shape[3]
            total, squares = total + mel.sum((0, 3)), squares + mel.square().sum((0, 3))
        mean = total / count
        self.mean.copy_(mean[..., None])
        self.std.copy_((squares / count - mean ** 2).clamp_min(1).sqrt()[..., None])  # en az 1 dB
