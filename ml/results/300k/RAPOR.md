# 300 bin klip, 26-27 Aralık 2026

**Sonuç:** Flow, 16 adaydan en yakını seçilince 4,75 dB ile regresyondan (5,90 dB) belirgin iyi. En yakın eğitim klibini (4,65 dB) ortalama log-mel'de geçemiyor, ortancada (3,98 / 4,27) ve spektral uzaklıkta (1,436 / 1,523) geçiyor. İki model de eğitim bitmeden aşırı öğrenmeye başladı; ölçümler `best.pt` ile yapıldı.

## Ses uzaklığı, 1000 test klibi (düşük iyi)

| | log-mel dB | ortanca | spektral | sessiz |
|---|---|---|---|---|
| doğru etiket, başka nota seed'i | 0.28 | 0.00 | 0.131 | 0 |
| en yakın eğitim klibi (mel) | 4.65 | 4.27 | 1.523 | 0 |
| flow, 16 adaydan en yakını (duyulan perde) | 4.73 | 3.99 | 1.428 | 22 |
| flow, 16 adaydan en yakını (gerçek nota) | 4.75 | 3.98 | 1.436 | 15 |
| regresyon (duyulan perde) | 5.83 | 4.91 | 1.528 | 10 |
| regresyon (gerçek nota) | 5.90 | 5.03 | 1.541 | 11 |
| flow, 1 aday (duyulan perde) | 6.76 | 5.64 | 1.655 | 29 |
| flow, 1 aday (gerçek nota) | 7.07 | 5.67 | 1.690 | 34 |
| ortalama patch | 18.86 | 19.08 | 3.345 | 0 |
| rastgele patch | 21.44 | 20.50 | 3.309 | 16 |

"Sessiz", 1000 klip içinde sessiz çıkan tahmin sayısı. "Gerçek nota": modele doğru nota verildi. "Duyulan perde": plugin'deki duruma benzer. Flow ile en yakın klip arasındaki 0,1 dB'lik fark için istatistik testi yapılmadı.

## İki model

| | regression | flow |
|---|---|---|
| Adım | 95.000 | 140.000 |
| Eğitim süresi | 55 dk | 110 dk |
| Hız / veri bekleme | ~3720 klip/sn / %0 | ~2740 klip/sn / %0 |
| En iyi adım (setin kaç turu) | 28.000 (12) | 86.000 (37) |
| Doğrulama kaybı, en iyi / son | 0,393 / 0,72 | 0,322 / 0,343 |
| Son eğitim kaybı | 0,20 | 0,276 |
| log-mel, tek cevap / 16 aday | 5,90 / - | 7,07 / 4,75 dB |
| ONNX farkı: parametre / süre (sn) | 5,8e-6 / 2,5e-5 | 1,4e-5 / 7,6e-5 |
| ONNX CPU süresi (pod) | 0,30 sn | 14,4 sn (16 aday, 32 adım) |

Tek cevapta regresyon daha iyi. Flow'un üstünlüğü 16 adayı motorda çalıp hedefe en yakınını seçmekten geliyor. Kayıplar farklı tanımlı, iki model arasında karşılaştırılamaz.

**Kayıp sonda hâlâ düşüyor mu?** Eğitim kaybı evet, doğrulama kaybı hayır. Regresyonda 28.000, flow'da 86.000 adımdan sonra doğrulama arttı. Aynı setle daha uzun eğitim fayda vermez.

## Guidance (doğrulama setinin 300 klibi, gerçek nota)

| Guidance | 16 adaydan en yakını, dB | Ortanca | Spektral | 1 aday, dB |
|---|---|---|---|---|
| 1 | 4,775 | 4,00 | 1,441 | 7,21 |
| 1,5 | 4,687 | 3,93 | 1,429 | 7,01 |
| **2** | **4,673** | 3,90 | 1,408 | 6,96 |
| 3 | 4,702 | 3,87 | 1,431 | 6,95 |

Ortalamanın standart hatası yaklaşık 0,2 dB; 1,5, 2 ve 3 arasında anlamlı fark yok. ONNX guidance 2 ile aktarıldı.

## Parametreler

Yalnızca duyulan parametreler sayılır. Sürekliler R² (1 kusursuz, 0 ortalamayı söylemek kadar), seçmeliler sınıf dengeli doğruluk. Sıra flow 16'ya göre.

- **En iyi:** env1_attack, duration, reverb_mix, env1_release, delay_time; reverb, delay ve osc B'nin açık olup olmadığı, filter_type.
- **En kötü:** osc_b_level, lfo2_amount, noise_level, env2_sustain, env2_attack; osc_a_coarse, osc_b_coarse, osc_b_table.
- Flow bir dağılımdan örnek çeker. Sesten okunamayan parametrede R²'si bu yüzden eksiye iner; regresyon aynı yerde ortalamaya yakın durup 0 civarında kalır. filter_cutoff'ta fark büyük: 0,68 / 0,30.
- osc_b_level ve noise_level'daki aşırı eksi R², modülü kapalı (-60 dB) tahmin etmekten geliyor olabilir. Doğrulanmadı.

### Sürekli (R²)

| parametre | regression | flow 16 | flow 1 | klip |
|---|---|---|---|---|
| env1_attack | 0.96 | 0.96 | 0.96 | 1000 |
| duration | 0.93 | 0.95 | 0.96 | 1000 |
| reverb_mix | 0.83 | 0.87 | 0.86 | 279 |
| env1_release | 0.84 | 0.83 | 0.86 | 1000 |
| delay_time | 0.90 | 0.79 | 0.79 | 294 |
| reverb_decay | 0.81 | 0.77 | 0.77 | 279 |
| delay_mix | 0.36 | 0.63 | 0.56 | 294 |
| delay_feedback | 0.66 | 0.62 | 0.59 | 294 |
| env1_sustain | 0.66 | 0.62 | 0.62 | 899 |
| osc_a_unison | 0.60 | 0.57 | 0.54 | 1000 |
| reverb_tone | 0.55 | 0.53 | 0.48 | 279 |
| env1_decay | 0.41 | 0.35 | 0.26 | 899 |
| filter_cutoff | 0.68 | 0.30 | 0.23 | 840 |
| noise_color | 0.37 | 0.25 | 0.24 | 271 |
| lfo1_rate | 0.30 | 0.02 | 0.12 | 763 |
| filter_drive | 0.31 | -0.05 | -0.11 | 840 |
| filter_resonance | 0.35 | -0.05 | -0.16 | 840 |
| lfo2_rate | 0.30 | -0.19 | -0.20 | 281 |
| env2_decay | -0.04 | -0.28 | -0.28 | 378 |
| env2_amount | 0.09 | -0.30 | -0.25 | 485 |
| env2_release | -0.01 | -0.39 | -0.38 | 485 |
| osc_a_warp_amt | 0.24 | -0.44 | -0.39 | 799 |
| osc_a_position | 0.13 | -0.46 | -0.64 | 1000 |
| osc_a_level | 0.11 | -0.49 | -0.56 | 649 |
| osc_a_level (A yalnız) | 0.10 | -0.56 | -0.65 | 351 |
| lfo1_amount | -0.11 | -0.60 | -0.67 | 763 |
| osc_b_unison | 0.18 | -0.66 | -0.63 | 532 |
| osc_b_position | -0.02 | -0.74 | -0.75 | 621 |
| osc_b_fine | 0.01 | -0.84 | -0.75 | 621 |
| osc_a_fine | 0.03 | -1.04 | -0.94 | 1000 |
| filter_keytrack | -0.03 | -1.09 | -1.01 | 824 |
| osc_b_warp_amt | 0.03 | -1.27 | -1.64 | 397 |
| env2_attack | -0.01 | -1.39 | -1.49 | 485 |
| env2_sustain | -0.03 | -1.83 | -1.86 | 378 |
| noise_level | -2.37 | -1.96 | -2.12 | 271 |
| lfo2_amount | -2.06 | -1.97 | -1.80 | 281 |
| osc_b_level | -5.90 | -6.08 | -7.09 | 532 |

### Seçmeli (dengeli doğruluk)

| parametre | regression | flow 16 | flow 1 | klip |
|---|---|---|---|---|
| reverb_on | 0.96 | 0.96 | 0.96 | 1000 |
| delay_on | 0.90 | 0.94 | 0.92 | 1000 |
| osc_b_on | 0.88 | 0.88 | 0.86 | 1000 |
| filter_type | 0.84 | 0.82 | 0.83 | 1000 |
| noise_on | 0.80 | 0.81 | 0.80 | 1000 |
| lfo1_on | 0.73 | 0.76 | 0.74 | 1000 |
| lfo2_on | 0.65 | 0.66 | 0.67 | 1000 |
| env2_on | 0.62 | 0.63 | 0.62 | 1000 |
| osc_a_warp_type | 0.60 | 0.56 | 0.55 | 1000 |
| osc_a_table | 0.52 | 0.48 | 0.47 | 1000 |
| lfo1_shape | 0.42 | 0.40 | 0.39 | 763 |
| lfo1_target | 0.48 | 0.39 | 0.40 | 763 |
| osc_b_warp_type | 0.38 | 0.34 | 0.36 | 621 |
| lfo2_target | 0.43 | 0.33 | 0.28 | 281 |
| lfo2_shape | 0.37 | 0.31 | 0.32 | 281 |
| env2_target | 0.33 | 0.30 | 0.28 | 485 |
| osc_b_table | 0.31 | 0.27 | 0.23 | 621 |
| osc_a_coarse | 0.16 | 0.11 | 0.02 | 1000 |
| osc_b_coarse | 0.08 | 0.06 | 0.03 | 621 |

## Süre ve maliyet

| İş | Süre |
|---|---|
| Veri, 302 bin klip (58-59 klip/sn, 6 thread) | 86 dk |
| Mel (~2680 klip/sn) | 2 dk |
| Regression: train / evaluate / export | 55 / 2,5 / 0,2 dk |
| Flow: train / guidance / evaluate / export | 110 / 7 / 14 / 1,5 dk |

2. aşama yaklaşık 4 sa 50 dk, provayla birlikte 5 sa 15 dk. RunPod API'si ücreti 0,50 veriyor (dolar/saat varsayıldı): **yaklaşık 2,6 dolar**, disk ücreti hariç.

## Sorunlar

- Eğitim ve ölçümde hata olmadı.
- Üretim hızını podun 5,1 çekirdeklik kotası sınırlıyor (ayrıntı: [prova raporu](../prova/RAPOR.md)).
- Veri seti `/root/ssv4-data` altında, pod durunca silinir. Yeniden üretmek bu pod'da 90 dakika sürer. Checkpoint, ONNX ve ses raporu `/workspace/ssv4/runs` altında kalır.

## Sonraki adım önerisi

1. **Daha çok veri, daha az tur.** İki model de 300 bin klibi ezberlemeye başlıyor. Önce aynı seed ile `LIMIT=100000` ve 300 bin karşılaştırılarak verinin ne kazandırdığı ölçülmeli; kazanç sürüyorsa 1 milyon klip, çekirdek kotası yüksek bir pod'da üretilmeli.
2. **Düzenlileştirme ve erken durdurma.** Dropout veya daha yüksek weight decay denenmeli; 300 bin için adım sayısı regresyonda ~30 bin, flow'da ~90 bin yeter.
3. **Flow'u hızlandırma.** 14 sn plugin için uzun. `sample_steps` 8 ve 16 doğrulama setinde denenmeli.
