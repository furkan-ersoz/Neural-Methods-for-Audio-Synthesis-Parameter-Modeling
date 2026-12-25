# Geçmiş ve düzeltmeler

## Zaman çizelgesi (2026)

| Tarih | Olay |
|---|---|
| Nisan–Mayıs | Planlama, literatür, ilk motor ve pilot veri |
| 1–2 Haziran | ISynth, şablon, DataGenerator, V1 ve V2 modelleri |
| 6–8 Haziran | V3 (70 parametre), sıralı model mimarisi |
| 10 Haziran | Exp003: çoğu parametre ortalama seviyesinde |
| 17 Haziran | Exp010: yalnızca OSC A ile öğrenme doğrulandı |
| 18 Haziran | Exp015: ara render ile eğitim |
| 19 Haziran | Exp017: tam karışım + ipucu, 30 bin ses, 13 ONNX |
| 19 Haziran sonrası | Plugin'e Exp017 entegrasyonu (commit edilmedi) |

## Deneyler

| Deney | Girdi | Veri | Not |
|---|---|---|---|
| Exp003 | Tam karışım | 20 bin | Eski mimari (model002–010) |
| Exp010 | Yalnızca OSC A | 20 bin | Doğrulama |
| Exp015 | Katmanın kendi render'ı | 20 bin | Gerçek seste kullanılamaz |
| Exp016 | (yalnızca config) | – | Çalıştırıldığına dair log yok |
| Exp017 | Tam karışım + %70 ipucu | 30 bin | Plugin'deki model |

## Vault notlarında eskimiş bilgiler

| Vault'ta | Gerçek |
|---|---|
| 9 model dosyası (model002–010) | İki dosya: model011 ve model012 |
| 8–9 parametreli türevlenebilir synth sürüyor | Türevlenebilir synth yok, 70 parametreli C++ motor var |
| V3 veri seti üretilmedi | Üretildi (S03D01, D15, D17), bu diskte V3 veri klasörü boş |
| Warp: sync, fm, rm, fold | sync, mirror, fold, ring |
| Filtre: 5 tip | 6 tip, Notch eklendi |
| Osilatörlerde pan var | Kaldırıldı, harmonic2/3 eklendi |
| "Çıkarımda ipucu sıfır, model bozulmaz" | Ölçüldü, belirgin bozuluyor |
| "noise_level, delay_mix neredeyse mükemmel" | noise_level ortalama seviyesinde, delay_mix veri setinde sabit |
| "LFO sayısının ses üzerinde etkisi az" | Asıl neden veri: LFO'lar klip süresine göre çok yavaş |
| SynthV4 var | Kaldırıldı, yalnızca derleme klasöründe izi var |

## `olcumler/` klasörü

- `motor_testi.cpp`, `midi_simulasyonu.cpp`, `mel_*`: motor, MIDI ve mel testleri
- `model_degerlendirme.cpp`, `onnx_calistir.py`, `r2_raporu.py`, `ses_yakinligi.py`: model ölçümleri
- `sonuc_*.txt`: ham çıktılar

`midi_simulasyonu.cpp`, ses atama kodunu `PluginProcessor.cpp`'den birebir alır. Dosyalar geçici bir ortamda derlendi, CMake'e henüz bağlı değil. `sonuc_motor.txt` 3. bölümünde amt=1.00 satırı ölçüm hatasıdır, doğrusu dosyanın sonundaki tabloda (+19 yarım ton).

## Bu incelemenin kapsamı

Ayrıntılı okunan: V3 motoru, plugin, çıkarım kodu, veri üreticinin çekirdeği, sıralı eğitim hattı, Exp010/015/016/017 kayıtları, vault notları. Yüzeysel bakılan: DataGenerator arayüzü, V1/V2 motorları, eski eğitim hattı. Makale PDF'leri okunmadı, `ssReview.txt` özeti kullanıldı. Plugin bir DAW içinde açılıp denenmedi.
