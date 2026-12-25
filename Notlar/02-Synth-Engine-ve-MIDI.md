# Synth motoru ve MIDI

Dosya kısaltmaları: **E** = `SynthEngineV3.cpp`, **P** = `PluginProcessor.cpp`.

## A. Çalarken karşılaşılacak MIDI hataları

| # | Sorun | Kanıt | Yer |
|---|---|---|---|
| M1 | **Akorda nota kayboluyor.** 8 ses doluyken gelen akorun bütün notaları aynı sesin kuyruğuna giriyor, ilki çalınırken kuyruk siliniyor. Release τ=0,8 s ile üçüncü 4 sesli akordan yalnızca 1 nota kaldı. | Ölçüldü | P:215–255, 286–302, 337–342 |
| M2 | **Takılı nota.** Çalınan bir ses için bekleyen notanın note-off'u, nota başlamadan gelirse yok sayılıyor. 4 ms'lik bir nota bütün tuşlar bırakıldıktan sonra da çalmaya devam etti. | Ölçüldü | P:355–362 |
| M3 | **Velocity hiç kullanılmıyor.** 0,1 ve 1,0 aynı seviyede. | Ölçüldü | P:331 |
| M4 | **Sustain pedalı, pitch bend, mod wheel, aftertouch ve All Notes Off yok.** CC123 sonrası nota sürdü. | Ölçüldü (CC64, CC123), diğerleri kodda görüldü | P:326–364 |
| M5 | **Reverb/delay kuyruğu sesleri dolduruyor.** Reverb'lü 16 kısa notadan sonra 8 sesin 6'sı hâlâ doluydu. M1'i tetikleyen durum bu. | Ölçüldü | P:311–315 |
| M6 | Ses yeniden kullanılınca `reset()` reverb ve delay kuyruğunu bir anda kesiyor. | Kodda görüldü | P:344, E:637 |
| M7 | Bekleyen nota ancak blok veya MIDI olayı sınırında başlıyor, bir bloğa kadar gecikiyor. | Kodda görüldü | P:279–303 |

**Çözüm:** Ses atamayı baştan yazmak. Kuyruk ve "ghost" yapısı yerine her nota için tek bir voice, çalma sırasında aynı voice içinde 3–5 ms geçiş, nota kimliğiyle eşleşen note-off, pedal durumu. Reverb ve delay sesler toplandıktan sonra tek kopya çalışmalı. Bu tek değişiklik M5 ve M6'yı da kapatır.

## B. Ses motoru hataları

| # | Sorun | Kanıt | Yer |
|---|---|---|---|
| S1 | **OSC A/B level ve ENV1/ENV2 osilatörleri ayrı kontrol etmiyor.** A level=1, B level=0 iken B aynı seviyede duyuluyor. | Ölçüldü | E:438, 534–539 |
| S2 | **Varsayılan patch boğuk.** `filter_env_amt` varsayılanı 0,0, bu da −1 (tam negatif) demek. Nötr değer olan 0,5'e göre 15 dB daha sessiz ve merkez frekansı 482 yerine 269 Hz. | Ölçüldü | `SynthParametersV3.h`, E:455 |
| S3 | **Sync warp perdeyi değiştiriyor.** 0,5'te +12, 1,0'da +19 yarım ton. Gerçek hard sync'te perde sabit kalır, tını değişir. | Ölçüldü | E:168–176 |
| S4 | **Fold warp, kare dalgada sesi tamamen kesiyor** (−148 dB). Miktar 0 iken de sesi değiştiriyor. | Ölçüldü | E:187–190 |
| S5 | **Stereo noise zarfın, filtrenin ve seviyenin dışında.** Nota bırakıldıktan 0,5 s sonra −13 dB'de sürüyor. | Ölçüldü | E:623–631 |
| S6 | **Her release'in sonunda tık.** Zarf %5 (−26 dB) seviyesinden bir anda 0'a iniyor. | Ölçüldü | E:801–806 |
| S7 | **Aliasing.** Testere dalgada harmonik dışı enerji C4'te −21 dB, C6'da −15 dB, C8'de −9 dB. | Ölçüldü | E:86–100 |
| S8 | **`reverb_decay` kuyruğu uzatmıyor.** RT60 her değerde aynı, yalnızca dry seviyesini değiştiriyor. | Ölçüldü | E:551–556 |
| S9 | **BP filtrede resonance ters.** Değer arttıkça bant 1,3 oktavdan 3 oktava genişliyor. | Ölçüldü | E:224–230 |
| S10 | **Uzun delay kayboluyor.** 1,5 s delay'de ses, yankı gelmeden kapanıyor. | Ölçüldü | `SynthEngineV3.h`, `isIdle()` |
| S11 | Delay tamponu 88.200 örnek: 44,1 kHz'de 2 s, 96 kHz'de 0,92 s. Knob ise 3 s'ye kadar gidiyor. | Kodda görüldü | `SynthEngineV3.h` |
| S12 | Dry/wet iki kez uygulanıyor: bir kez JUCE Reverb içinde, bir kez dışında. | Kodda görüldü | E:553–576 |
| S13 | Tek ses 1,0 tepe seviyesini aşabiliyor (250 rastgele patch'in 91'i, en yüksek 3,06). Limiter yok. | Ölçüldü | |

**İyi haber:** 250 rastgele patch'te NaN veya patlama yok. İşlem yükü de sorun değil: her şey açıkken 8 ses bir çekirdeğin yaklaşık %19'u (44,1 kHz, bu Mac'teki sanal makinede).

## C. Kararlılık riskleri (kodda görüldü)

- Editor, model çalışırken kapatılırsa callback silinmiş nesneye erişiyor (`PluginEditor.cpp:254`). `FrameSection.cpp:49` da aynı risk altında. Çökme sebebi olabilir.
- `processBlock` her blokta bellek ayırıyor: iki vektör ve 70 parametre için metin araması. Küçük buffer'da çıtırtı riski.
- `isBusesLayoutSupported` yok. Host mono çıkış isterse `getWritePointer(1)` geçersiz.
- Parametre yumuşatma yok, knob çevirirken zipper sesi beklenir.

## D. V4 motor önerisi

```
OSC A × level ─┐
OSC B × level ─┼─ mikser → drive → filtre → amp (ENV1 × velocity) ─→ ses toplamı → delay → reverb → limiter
Noise × level ─┘                    ↑
                         ENV2 = filtre/mod zarfı
```

- ENV1 amp, ENV2 filtre/mod zarfı olur. Klasik subtractive düzen budur: müzisyen için tanıdık, model için ayırt edilebilir.
- Osilatör: PolyBLEP, gerçek hard sync, normalize fold.
- Filtre: TPT/SVF. Resonance bütün tiplerde aynı yönde çalışır.
- LFO: 0,1–20 Hz, tempo sync, nota başında faz sıfırlama seçeneği.
- `osc_b_semitone_ofs` kalkar, `osc_b_pitch_coarse` ile aynı işi yapıyor.
- `reverb_decay` ve `reverb_size` tek bir gerçek "decay" parametresine iner.
- Her hata için bir regresyon testi. `olcumler/` altındaki testler başlangıç noktası.

**Sıra önemli:** Motorun sesini değiştiren her düzeltme eski veri setini ve modeli geçersiz kılar. Motor, yeni veri üretilmeden önce dondurulmalı.
