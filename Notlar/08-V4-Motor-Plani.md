# SynthV4 motor planı

25 Aralık 2026. Bu dosya V4 için geçerli kaynaktır. 02 ve 06 ile çelişirse burası doğrudur.

## Kararlar

| Konu | Karar |
|---|---|
| Amaç | Geniş ses yelpazesi ve modelin öğrenebildiği bir motor. Belirli bir karakter hedeflenmiyor |
| Temel | Wavetable osilatör + warp/FM + filtre + efekt |
| V3 | Yalnızca karşılaştırma için git etiketinde kalır. Uyumluluk hedefi yok |
| Kod | V3 motoru kopyalanmaz, yeni yazılır. Ortak kod gerektiğinde değiştirilebilir |
| Sıra | Motor → çalma testleri → arayüz → model eğitimi |
| Çalma | Yalnızca polifonik, 16 ses. Mono, legato ve glide V4'te yok |
| Kesin istenenler | Tıksız release, velocity, sustain pedalı, pitch bend |
| Model | Şu an kapsam dışı. Notları: [10-Model-Plani-Sonra.md](10-Model-Plani-Sonra.md) |
| Arayüz | Sinyal akışı ve canlı nöral akış, motorun gerçek değerlerini çizen ekranlar, düz ve koyu görünüm |

**Şimdilik beklemede:** hedefin gölgesi, kilitle ve yeniden ara, aday haritası, katman katman dinleme.

## Sinyal yolu

```
OSC A × level ─┐
OSC B × level ─┼→ filtre (drive içinde) → amp (ENV1 × velocity) → sesler toplanır → delay → reverb → limiter
Noise × level ─┘
ENV2, LFO1, LFO2 → seçilen hedefe modülasyon
```

Her kaynağın seviyesi karışımdan önce uygulanır. Delay ve reverb bütün sesler için tek kopyadır.

**Aliasing:** Wavetable'lar oktav başına bant sınırlı kopyalarla çalınır. Osilatör, warp ve FM 2 kat örneklemeyle hesaplanır, test geçmezse 4 kata çıkılır. Kullanıcıya knob olarak görünmez.

**Ekranlar için hazırlık:** Motor her blokta dalga şekli, filtre eğrisi, zarf/LFO konumu, modülasyon miktarları ve çıkış seviyesini kilitsiz bir kopyayla dışarı verir. Arayüz bunu okur.

## Parametreler: 47

| Modül | Parametreler | Sayı |
|---|---|---|
| OSC A | table, position, warp_type, warp_amt, coarse, fine, unison, level | 8 |
| OSC B | aynı | 8 |
| Noise | color, level | 2 |
| Filter | type, cutoff, resonance, drive, keytrack | 5 |
| ENV1 (amp) | attack, decay, sustain, release | 4 |
| ENV2 (mod) | attack, decay, sustain, release, target, amount | 6 |
| LFO1, LFO2 | rate, shape, amount, target | 8 |
| Delay | time, feedback, mix | 3 |
| Reverb | decay, tone, mix | 3 |

Çalma kontrolleri (sesin tarifine dahil değil): master volume, master tune, pitch bend aralığı, velocity miktarı.

- **Wavetable:** 8 tablo, tablo başına 64 kare. Tabloları kendimiz kodla üretiriz (sine–saw–square, PWM, harmonik ekleme, formant, organ, dijital, vokal benzeri, metalik). Lisans derdi olmaz.
- **Warp tipleri:** off, bend/PWM, sync, fold, FM. FM yalnızca OSC A'da ve B'den gelir. B'de FM seçeneği yoktur.
- **Filtre tipleri:** off, LP12, LP24, HP12, BP12, notch.
- **LFO:** 0,1–20 Hz. sine, triangle, saw, square, sample & hold.
- **Modülasyon hedefleri:** off, pitch, osc A position, osc A warp, osc B position, cutoff, level.
- **Bypass bayrağı yok.** Level 0, mix 0, amount 0 veya tip "off" kapalı demektir. 

Aralıklar gerçek birimle tanımlanır (Hz, ms, dB, yarım ton). Log eğri yalnızca bir yerde, şemada durur.

### Kesinleşen ayrıntılar (25 Aralık 2026)

Bütün kararların gerekçeleri: [11-V4-Kararlar.md](11-V4-Kararlar.md)

Birim, aralık, eğri ve varsayılanların tek kaynağı `synths/SynthV4/schema/synth_v4.json`.

- **Unison:** Sabit 7 kopya. Knob detune (0–50 cent) ve stereo genişliğini birlikte açar, 0'da tek ses kalır.
- **Mod wheel:** Patch'ten bağımsız vibrato, 5,5 Hz, en fazla ±50 cent.
- **FM:** B'yi level'dan önce alır, derinliği yalnızca A'nın `warp_amt` değeri belirler. "Level 0 kapalı demektir" kuralının tek istisnası: A'nın warp tipi FM iken B level kapalı olsa da B, A'nın tınısını değiştirir. B'nin kendisi duyulmaz.
- **Level hedefi:** Bütün sesin seviyesi, filtreden sonra. Yalnızca kısar, patch seviyesinin üstüne çıkarmaz.
- **%100 modülasyon:** pitch ±24 yarım ton, cutoff ±5 oktav, position ve warp ±%100, level tam kısma.
- **LFO:** Her ses için ayrı, nota başında faz sıfırlanır.
- **Filtre off** iken drive da kapalıdır.
- **Voice stealing:** Çalınan ses kendi yerinde 4 ms'de söner, yeni nota boş yerde hemen başlar.

**Osilatör (B1):**
- Warp dalganın bir periyoduna uygulanır, periyot frekans alanında bant sınırlanır ve wavetable gibi çalınır. Değişiklikler yaklaşık 3 ms'lik geçişle duyulur. FM örnek örnek hesaplanır.
- 2 kat örnekleme testleri geçti, 4 kata çıkılmadı. Örnekleme düşürücünün gecikmesi 48 örnek.
- **Bend:** ilk yarım periyot %50'den %5'e daralır. **Sync:** oran 1–8 kat, periyot boyunca azalan seviye tam sayı oranlarda da perdeyi korur. **Fold:** 1–6 kat sürme, düz dalgalar susmasın diye içine sine karışır. **FM:** en yüksek modülasyon indeksi 5, B'nin 32 harmoniğe kadarı kullanılır.
- Wavetable kareleri ve warp miktarı gürlüğü değiştirmez. Telafi 20 kHz altına göre hesaplanır.
- Dinleme örnekleri: `SynthV4RenderSamples <klasör>`, işlem yükü: `SynthV4RenderSamples --bench`.

Derleme klasörü `cmake-build-release`, CLion'daki Release profiliyle aynı:

```bash
cmake -S . -B cmake-build-release -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release && cmake --build cmake-build-release -j7 && ctest --test-dir cmake-build-release -j4
```

V1–V3, şablon ve DataGenerator için `-DSMARTSYNTH_BUILD_LEGACY=ON`.

## Nereden ne geliyor

| Parça | Karar |
|---|---|
| JUCE, CMake kurulumu | Kullan |
| `ISynth`, `SynthRegistry` | Şimdi dokunma. V4 kendi sade arayüzünü kullanır: parametre, nota, render, reset |
| `ParamCodec` | Fikri kullan, gerçek birimleri de çevirsin |
| `SynthEngineV3`, `SynthParametersV3` | Kullanma, baştan yaz |
| Ses atama ve MIDI (`PluginProcessor`) | Baştan yaz, motorun içine taşı |
| DataGenerator, `NeuralNetworks/`, `InferenceEngine`, `MelSpectrogram` | Şimdi dokunma, model aşamasında ele alınacak |
| `SynthVersionAdder.py`, şablon | Kullanma |
| V3 arayüzü | Kullanma, Faz D'de baştan |
| `Notlar/olcumler/` | V4 testlerinin başlangıcı |

## Klasörler

```
synths/SynthV4/
  schema/synth_v4.json      tek parametre kaynağı
  Engine/                   Oscillator, Wavetables, Noise, Filter, Envelope, Lfo,
                            Voice, VoiceManager, Effects, SynthEngine
  Tests/                    otomatik testler + ses örneği üretici
  Plugin/                   önce JUCE'nin hazır parametre ekranı
```

## Fazlar

### A. Zemin
- V3'ün bugünkü halini commit et, `arsiv-v3` etiketi koy. `v4-engine` dalını aç
- Şemayı yaz, C++ tablosunu ondan üret
- Boş motor, test hedefi ve plugin derlensin

**Bitti:** Plugin Cubase'de açılıyor, 47 parametre gerçek birimle görünüyor.

### B. Motor
Her modül testiyle birlikte biter:

| Modül | Geçmesi gereken test |
|---|---|
| Osilatör | Harmonik dışı enerji C4'te −60 dB, C7'de −40 dB altında. Warp ve FM en yüksekteyken C5'te −40 dB altında |
| Warp | Miktar 0 iken ses değişmez. Sync ve fold perdeyi değiştirmez, hiçbir ayar sesi susturmaz |
| Mikser | A level 0 iken A duyulmaz (−80 dB altı), B için de aynı |
| Noise | Kırpma yok. Renkler arası gürlük farkı 1 dB içinde. Nota bitince susar |
| Filtre | Resonance bütün tiplerde bandı daraltır. Hızlı cutoff hareketinde kararlı |
| Zarf | Release −80 dB'ye kadar iner, tık yok. Hızlı tekrar basmada ve ses çalınmasında (voice steal) tık yok |
| Efektler | Decay arttıkça RT60 artar. En uzun delay'de yankı kaybolmaz |
| Voice/MIDI | V3'teki M1–M7 senaryoları geçer. 16 ses doluyken basılan 4 sesli akorun 4 notası da çalar. Velocity, sustain, bend, mod wheel, CC120/123 çalışır |
| Genel | 44,1/48/96 kHz'de çalışır, 2.000 rastgele patch'te NaN yok, audio thread'de bellek ayırma yok |

**Bitti:** Bütün testler geçiyor.

### C. Dinleme ve dondurma
- Hazır parametre ekranıyla Cubase'de çal
- 30 elle yapılmış preset: bas, lead, pad, pluck, key, çan, efekt
- Her parametre için duyulurluk ölçümü: knob değişince ses ne kadar değişiyor? Duyulmayan parametre çıkarılır
- Birbirinin aynısını yapan parametre çifti var mı, ölç

**Bitti:** Sen sesten memnunsun ve motor `v4-engine-1.0` olarak donduruldu. Arayüz bu sesi değiştirmez, model de bu sürümle eğitilir.

### D. Arayüz
Motor bitince ayrı bir promptla başlar.
- Modül ekranları motorun gerçek değerlerini çizer
- Sinyal akışı ve canlı nöral akış iki ayrı renk
- Düz, koyu, sade görünüm

**Bitti:** 47 parametrenin hepsi arayüzden kontrol ediliyor, ekranlar çalan sesi gösteriyor, pencere her boyutta sığıyor.

### E. Model
Şu an kapsam dışı: [10-Model-Plani-Sonra.md](10-Model-Plani-Sonra.md)

## Açık konular
- 8 tablonun son listesi Faz C'de dinleyerek kesinleşir

## Test komutları
- Bütün testler: `ctest --test-dir cmake-build-release -j7`
- Gerçek ses kartı ve ekranla (kısa bir nota duyulur): `cmake-build-release/synths/SynthV4/SynthV4PluginTests Device.`
- Duyulurluk ölçümü (45 sn): `cmake-build-release/synths/SynthV4/SynthV4Audibility`
- Dinleme WAV'ları: `cmake-build-release/synths/SynthV4/SynthV4RenderSamples synths/SynthV4/listening`

## Veri üretici
```bash
cmake --build cmake-build-release -j7 --target SynthV4DataGen
cmake-build-release/synths/SynthV4/SynthV4DataGen --out synths/SynthV4/local/data/deneme --clips 1000 --wav 20
python3 synths/SynthV4/DataGen/report.py synths/SynthV4/local/data/deneme
```
RunPod'da: `synths/SynthV4/DataGen/runpod.sh --out /workspace/set --clips 100000`

## Durum
- [x] A. Zemin (Cubase'de açılış henüz denenmedi)
- [x] B1. Osilatör ve wavetable
- [x] B2. Noise, mikser, filtre
- [x] B3. Zarflar, LFO, modülasyon
- [x] B4. Sesler ve MIDI
- [x] B5. Efektler ve dayanıklılık
- [x] C. Dinleme ve dondurma: Furkan dinleyip onayladı, motor 26 Aralık 2026'da `v4-engine-1.0` olarak donduruldu
- [x] D. Arayüz (Cubase'de deneme Furkan'da)
- [x] E. Model plugin'de (Cubase'de deneme Furkan'da), ayrıntı [11](11-V4-Kararlar.md) H bölümünde
