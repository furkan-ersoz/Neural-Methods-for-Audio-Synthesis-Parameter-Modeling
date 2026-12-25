# Mimari: bugünkü gerçek durum

## Akış

```
DataGenerator (C++)  →  WAV + CSV  →  mel (librosa)  →  13 ayrı model (PyTorch)  →  ONNX
                                                                                     ↓
Plugin (JUCE):  ses dosyası → mel (C++) → door → osc_a → osc_b → ... → delay → parametreler → motor
```

## Bileşenler

| Bileşen | Yer | Durum |
|---|---|---|
| Ortak arayüz | `Shared/ISynth.h`, `ParamCodec.h` | Çalışıyor |
| Örnekleme profilleri | `Shared/SamplingProfiles/` | Çalışıyor, dağılımlar sorunlu |
| Güncel motor | `synths/SynthV3/AudioEngine/` | 70 parametre, 12 modül |
| Plugin | `synths/SynthV3/Plugin/` | VST3 + Standalone. AU yok |
| Veri üretici | `DataGenerator/` | GUI + CLI |
| Eğitim hattı | `NeuralNetworks/sequenced_*.py` | Çalışıyor |
| Modeller | `model012` (door), `model011` (12 modül) | Son deney: Exp017 |

## Modüller ve parametre sayıları

osc_a 10, osc_b 10, noise 3, filter 6, env1 7, env2 7, lfo1–4 dörder, reverb 6, delay 5. Toplam 70. Ayrıca modelin tahmin etmediği dört kontrol var: amplitude, master volume, pan, tune.

Kategorik değerler (koddaki güncel hali):
- warp_type: sync, mirror, fold, ring
- filter_type: LP12, LP24, BP, HP12, HP24, Notch
- lfo_shape: sine, triangle, saw, square
- lfo_target: pitch, filter_cutoff, level, warp
- noise_color: white, pink, brown

## Motorun gerçek sinyal yolu

```
OSC A ─┐
OSC B ─┼─ toplanır → filtre → (× ENV1 × A level) + (× ENV2 × B level) → reverb → delay → çıkış
Noise ─┘                                              stereo noise doğrudan çıkışa ┘
```

Reverb ve delay her ses (voice) için ayrı çalışıyor.

## Planlanıp henüz olmayanlar

- Kaynak ayrıştırma (Demucs)
- Yüklenen seste nota/perde tespiti ve kırpma
- Dalga formu gösterimi, hedef ile sonucu karşılaştırma
- Türevlenebilir synth veya ses tabanlı kayıp
- Gerçek kayıtlarla değerlendirme
