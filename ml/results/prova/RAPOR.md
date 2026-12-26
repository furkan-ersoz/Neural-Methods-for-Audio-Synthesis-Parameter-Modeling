# Prova: 2000 klip, 26 Aralık 2026

**Sonuç: geçti.** İki modelde eğitim kaybı düşüyor, `rapor.html` ve ONNX üretildi, ONNX PyTorch ile eşleşiyor, `--resume` 1000. adımdan sürdü. Model kalitesi bu provada ölçüt değildi.

Pod: RTX 3090 24 GB, Threadripper PRO 3955WX. Sunucuda 32 thread görünüyor, konteynerin kotası **5,1 çekirdek** (`cpu.max` 510000/100000), 100 GB RAM. PyTorch 2.8.0+cu129.

## Adım süreleri

| Adım | regression | flow |
|---|---|---|
| train, 1000 adım (batch 128) | 45 sn | 60 sn |
| evaluate, 200 klip | 27 sn | 166 sn |
| export | 13 sn | 114 sn |
| resume, 1000 → 1050 | - | 13 sn |

Kurulum 2 dk 14 sn. İlk derleme ve testler yaklaşık 3 dakika.

## Benchmark

| Model | Batch | Klip/sn | Bellek | Veri bekleme |
|---|---|---|---|---|
| regression | 128 | 3809 | 1,7 GB | %0 |
| regression | 256 | 4022 | 3,2 GB | %0 |
| flow | 128 | 2782 | 2,3 GB | %0 |
| flow | 256 | 2969 | 4,4 GB | %0 |

Batch 256 yalnızca %6-7 hızlı; 128 ile devam.

## Veri ve mel hızı

Veri 56-57 klip/sn (6 thread), mel 1660-2120 klip/sn. GPU boşken üretim hızı:

| Thread | Klip/sn | Kullanılan çekirdek | Kota kısması (dönem) |
|---|---|---|---|
| 1 | 12,8 | 1,01 | 0/117 |
| **6** | **56,5** | 4,97 | 135/142 |
| 8 | 53,0 | 4,95 | 145/151 |
| 16 | 36,1 | 4,99 | 214/222 |
| 32 | 22,2 | 5,00 | 351/361 |

Hızı kota sınırlıyor. 6 thread en hızlı ayar; fazlası yavaşlatıyor. Derleme Release (`-O3 -DNDEBUG`). 6, 8, 16 ve 32 thread aynı dosyaları üretti.

## Kayıp ve eşleşme

| | regression | flow |
|---|---|---|
| Eğitim kaybı, ilk → son kayıt | 0,640 → 0,071 | 1,457 → 0,500 |
| Doğrulama kaybı, en iyi / son | 0,600 / 0,799 | 0,537 / 0,539 |
| ONNX farkı: parametre (aralığa oran) / süre (sn) | 3,2e-6 / 6,1e-6 | 5,5e-5 / 3,3e-6 |
| ONNX CPU süresi | 0,40 sn | 22,3 sn (16 aday, 32 adım) |

Regresyonun doğrulama kaybı 250. adımdan sonra artıyor: 2000 klibi ezberliyor.

## Ses uzaklığı, 200 test klibi (log-mel, dB)

| | dB |
|---|---|
| doğru etiket, başka nota seed'i | 0,39 |
| en yakın eğitim klibi | 5,80 |
| flow, 16 adaydan en yakını | 7,14 |
| regresyon | 9,49 |
| flow, 1 aday | 11,93 |
| ortalama patch | 18,85 |
| rastgele patch | 21,40 |

Bu sette iki model de en yakın eğitim klibini geçemiyor.

## Sorunlar

- `DataGenReader` testi ilk koşuda düştü: apt'nin matplotlib'i imajdaki numpy 2 ile açılmıyor. `ml/runpod.sh` artık testi venv Python'uyla koşuyor. Düzeltmeden sonra yalnızca bu test yeniden koşuldu ve geçti; diğer 39 test ilk koşuda geçmişti.
- `runpodctl` 1.14 `pod get` ve `pod stop` söz dizimini tanımıyor; eski söz dizimiyle `get pod` "Unauthorized" veriyor. Pod'u durdurma yetkisi doğrulanamadı.
- Flow'un ONNX araması bu CPU'da 22 sn sürüyor; plugin için uzun.

## 300 bin klip tahmini

| İş | Süre |
|---|---|
| Veri | 88 dk |
| Mel | 3-5 dk |
| Ölçüm, guidance, export, push | 40 dk (ayrılan) |
| Eğitime kalan (5 saatten) | yaklaşık 165 dk: regression 55 dk (~97 bin adım), flow 110 dk (~143 bin adım) |

Disk: ses 101 GB + mel 29 GB, boş yer 198 GB.
