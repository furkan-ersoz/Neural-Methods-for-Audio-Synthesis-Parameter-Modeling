# AI modelleri

## 1. Doğruluk: raporlanan ve gerçek

MSE'yi 0,083 ile karşılaştırmak yanıltıcıydı. O değer yalnızca 0–1 arası düzgün dağılım için geçerli. `osc_a_level` 0,5–1 aralığından seçiliyor, varyansı 0,02. Yani 0,019 MSE "iyi" değil, ortalamayı söylemekle aynı. `reverb_mix` ve `delay_mix` ise veri setinde sabit, "mükemmel" sonuçları bundan.

Bu yüzden R² kullanıyorum: **1 = kusursuz, 0 = her zaman ortalamayı söylemek, negatif = ondan da kötü.**

Exp017, bellekte üretilen 590 yeni ses, değişen 68 parametre:

| Koşul | R² > 0,5 olan | R² < 0,1 olan |
|---|---|---|
| Rapordaki koşul (ara render + doğru önceki parametreler) | 10 | 43 |
| Gerçek kullanım, FFT düzeltilmiş | 4 | 53 |
| **Plugin'in bugünkü hali** | **0** | **64** |

İlk satır, rapordaki MSE'leri yakından tekrar üretiyor. Test düzeneği bu yüzden güvenilir.

Gerçek kullanımda öğrenilmiş sayılabilecek dört parametre: `noise_color` 0,91, `filter_type` 0,82, `osc_a_pitch_coarse` 0,69, `env1_attack` 0,59.

**Door modeli** (FFT düzeltilmiş, parantezde "hep çoğunluğu söyle" oranı): osc_b %87 (53), noise %98 (74), filter %96 (85), reverb %86 (80), delay %84 (80), LFO sayısı %25 (23). İlk üçü gerçekten öğrenilmiş, reverb ve delay az, LFO sayısı hiç.

## 2. Neden böyle: kök nedenler

**K1. Plugin'de FFT hatası (ölçüldü).** JUCE'nin gerçek girişli FFT'si örnekleri art arda bekliyor, kod aralara sıfır koyuyor. 1000 Hz sinüs 496 Hz'de görünüyor. Aynı hata şablonda, V1'de ve V2'de de var.
Düzeltme, `MelSpectrogram.cpp:118`: `buf[(size_t)i] = windowed[(size_t)i];` Bununla librosa'dan fark 0,0000.

**K2. Kopya kâğıdı (ölçüldü).** Exp015 ve Exp017 modele her katmanın ara render'ını veriyor. Gerçek bir kayıtta bu render yok, plugin sıfır gönderiyor. `osc_a_pitch_coarse` bu yüzden 0,97'den 0,69'a, `osc_a_blend` 0,83'ten 0,26'ya düşüyor.

**K3. Log örnekleme iki kez uygulanıyor (ölçüldü).** Knob'lar zaten logaritmik, üstüne veri üretici de log örnekliyor (`ParamConfigResolver.cpp`). Sonuç:
- LFO'ların %76'sı 0,1 Hz'in altında, yalnızca %8'i 1 Hz'in üstünde. Klip içinde en az bir tam tur atan LFO oranı %6.
- Attack'ların %75'i 5 ms'nin altında. Render'a eklenen 20 ms fade-in bunları zaten gizliyor.
- Delay sürelerinin %77'si 20 ms'nin altında, yani yankı değil tarak filtre.

**K4. LFO etiketleri kayık (ölçüldü).** Üretici rastgele LFO slotlarını açıyor (`DatasetWriter.cpp:218–234`), eğitim ise "sayı ≥ 1 ise LFO1 aktif" varsayıyor (`sequenced_dataset.py:112`). LFO1 eğitim satırlarının %37'sinde LFO1 aslında kapalı. Exp015'te target hatasının LFO1'den LFO4'e düzenli düşmesi (0,137 → 0,065) bununla uyumlu.

**K5. Dosya uzunluğu cevabı sızdırıyor.** Uzunluk attack, decay ve release'ten hesaplanıyor. Model ayrıca batch'teki sıfır dolguya bağımlı: dolgu kalkınca `env1_decay` R² 0,24'ten −9'a düşüyor (ölçüldü). Zarf sonuçlarının ne kadarının gerçek öğrenme olduğu bilinmiyor.

**K6. Tek nota.** Bütün veri MIDI 60. `filter_keytrack` bu notada matematiksel olarak etkisiz (ölçüldü), öğrenilemez. Kullanıcının sesi başka notadaysa model bunu tanımıyor.

**K7. Motor belirsizlikleri.** A/B level ve ENV1/ENV2 simetrisi, sync'in perdeyi değiştirmesi, `reverb_decay`. Ayrıntı [02](02-Synth-Engine-ve-MIDI.md).

**K8. Zarf katmanlarının ipucu boş.** f04, f05 ve f06 aynı bayraklarla render ediliyor, ENV1 daha f01'de var. Zarf modeli "öncesi ve sonrası" farkı göremiyor (kodda görüldü).

**K9. Kategorikler regresyonla eğitildi.** Exp017'de bütün `categorical_params` boş. LFO şekli gibi sıralaması olmayan bir seçimde bu, ortalamayı öğretir.

**K10. Veri parçalanıyor.** Filter modeli 27.000 sesten yalnızca 4.365'ini görüyor. Her modül kendi CNN'ini sıfırdan öğreniyor.

## 3. Frame tabanlı sequenced learning mantıklı mı?

**Bugünkü haliyle hayır.** Üç nedeni var:
1. Zincirin dayandığı ara render'lar gerçek seste yok (K2).
2. İlk modellerin hatası sonrakilere geçiyor. `osc_b_pitch_coarse`, önceki parametreler doğru verilirse 0,68, tahmin edilirse 0,40.
3. 13 ayrı model aynı mel'i 13 kez işliyor ve veriyi bölüyor (K10).

**Fikrin değerli kısmı kalmalı:**
- Modül bilgisi config'de, arayüzde ve hata raporunda durur.
- "Ara render'a bak, farkı düzelt" fikri tersine çevrilir. Plugin'de gerçek motor var: tahmini çal, hedefle karşılaştır, düzelt. İpucu bu kez gerçekten elimizde olur.
- Modüller arası bağımlılık tek modelin içinde kurulur.

## 4. Önerilen yol

### Adım 1: motorla arama (yeni eğitim gerektirmez)
Model bir başlangıç verir, motor adayları çalar, hedefe yaklaşanlar kalır. İlk deneme (16 ses):

| Başlangıç | Önce | 100 deneme | 400 deneme |
|---|---|---|---|
| Bugünkü model (FFT düzeltilmiş) | 9,7 dB | 4,9 dB | **3,5 dB** |
| Rastgele patch | 13,7 dB | 7,4 dB | 5,1 dB |

400 deneme ses başına tek çekirdekte yaklaşık 13 s sürdü. Model işe yarıyor: aramayı iyi bir yerden başlatıyor. Arama basit bir evrimsel yöntemdi, CMA-ES veya JADE ile iyileşebilir.

### Adım 2: tek model
Ortak kodlayıcı (Audio Spectrogram Transformer veya ResNet) ve bütün parametreler için ayrı başlıklar. Kendi literatür tablondaki 11 numaralı çalışmada, aynı 16 parametrede AST'nin MSE'si 0,031, CNN'inki 0,094 (1 milyon örnek).
- Kategorik: cross-entropy. Sürekli: L1 veya bin'li sınıflandırma.
- Kapalı modülün parametreleri kayba girmez.
- Duyulmayan parametre de girmez: değiştirildiğinde ses değişmiyorsa maskelenir.
- LFO'lar hıza göre sıralanır, simetri kalkar.

### Adım 3: üretken model
Bir sesi birden çok patch verebilir, regresyon bunların ortalamasını söyler. Flow matching olası patch'lerden örnek çeker. Üç güncel çalışma:
- Hayes ve ark., ISMIR 2025 (arXiv 2506.07199): Surge XT'de flow matching, regresyondan iyi.
- Synth-JEPA, 2026 (arXiv 2609.31024): ses ve parametreyi ortak uzaya koyup orada arıyor, flow matching'den iyi sonuç bildiriyor. Yaklaşık 53 milyon parametre.
- Instrumental, 2026 (arXiv 2603.15905): 28 parametreli synth + CMA-ES. Bizim adım 1'e en yakın çalışma. Aralığı sınırlanmamış parametrelerin aramayı bozduğunu bildiriyor.

### Veri
- Knob değerleri düzgün dağılımdan, log dönüşümü yalnızca motorda.
- Notalar C1–C6, velocity değişken. Nota bilgisi modele girdi olarak verilir (plugin'de perde tespiti yapılır).
- Sabit 4 s klip, nota süresi parametrelerden bağımsız ve rastgele.
- Aktif LFO en az bir tur atacak şekilde seçilir.
- 100 bin ile başla, öğrenme eğrisi hâlâ iniyorsa 1 milyona çık. FinalOnly modu yeterli, ara render gerekmiyor.
- Gerçek dünya için: rastgele EQ, hafif gürültü, reverb eklenmiş kopyalar.

### Değerlendirme (bundan sonra her deneyde)
1. Uçtan uca ses farkı: tahmini çal, hedefle karşılaştır.
2. Plugin'le aynı koşul: ipucu yok, önceki parametreler tahmin, batch 1.
3. Her parametre için R². Temel çizgi: ortalama ve rastgele patch.
4. Sabit bir gerçek ses seti: başka synth'lerden 50, eski kayıtlardan 50 ses.
5. Python ve C++ mel çıktısının eşitliği otomatik test.

## 5. Parametre parametre plan

"İpuçlu" = rapordaki koşul. "Gerçek" = plugin koşulu, FFT düzeltilmiş. Bütün liste: `olcumler/sonuc_modeller.txt`.

| Parametreler | İpuçlu R² | Gerçek R² | Engel | Yapılacak |
|---|---|---|---|---|
| osc pitch_coarse | A 0,97, B 0,71 | A 0,69, B 0,40 | Sync perdeyi kaydırıyor, tek nota | Sync düzelt, perde tespiti, sınıflandırma |
| osc pitch_fine | ~0 | ~0 | 128 mel ince perdeyi göstermiyor | CQT veya f0 girdisi, son ayarı arama yapsın |
| osc waveform, blend, detune | A 0,56–0,83 | A 0,17–0,26 | İpucuna bağımlı | Tek model, daha çok veri |
| osc warp_type, warp_amt | A 0,87 / 0,42 | A 0,35 / 0,05 | Regresyon, fold ve sync hataları | Cross-entropy, warp düzelt |
| osc_a / osc_b level | 0,07 / 0,00 | −0,02 / −0,01 | Motor simetrisi, dar aralık | V4 mikser |
| harmonic2, harmonic3 | 0,15 / 0,18 | 0,08 / 0,07 | Dalga şekliyle karışıyor | V4'te gerekli mi, karar ver |
| osc_b_phase, semitone_ofs | −0,01 / 0,18 | −0,04 / 0,08 | Duyulmuyor / coarse ile aynı iş | Tahminden çıkar / sil |
| noise color | 0,98 | 0,91 | Yok | Koru |
| noise level, stereo | 0,11 / −0,02 | 0,17 / −0,05 | Dar aralık, mono girdi | Aralığı aç, stereo mel |
| filter type | 0,85 | 0,82 | Yok | Cross-entropy ile koru |
| filter cutoff, resonance | 0,16 / 0,00 | 0,03 / −0,11 | Yalnızca 4.365 örnek, resonance davranışı | V4 filtre, tek model |
| filter env_amt | 0,36 | 0,32 | Az örnek | Tek model |
| filter drive, keytrack | −0,05 / 0,00 | −0,06 / −0,22 | Tek nota | Çok nota, keytrack'i tahminden çıkar |
| env attack, release | env1 0,60 / 0,62 | env1 0,59 / 0,33 | Uzunluk sızıntısı, kısa değerler | Sabit klip, düzgün örnekleme, zaman çözünürlüğü |
| env hold, decay, sustain | env1 0,04 / 0,24 / 0,41 | env1 0,04 / −9 / 0,11 | Dolguya bağımlılık | Maskeli havuzlama, zaman eksenini koru |
| env atk/dec curve | ~0 | ~0 | Etkisi küçük | Tahminden çıkar, aramaya bırak |
| lfo rate, depth, shape, target | ~0 | ~0 | K3, K4, K9 | Hepsini düzelt, 2 LFO'ya in, uzun klip |
| reverb size, damping, width, predelay | ~0 veya altı | ~0 | Kısa kuyruk, mono girdi | V4 reverb, 4 s klip, stereo |
| delay time, feedback, filter | ~0 veya altı | ~0 veya altı | K3 | Düzgün örnekleme, otokorelasyon girdisi |

Hedef: modelin tahmin ettiği parametreyi 70'ten 35–40'a indirmek. Kalanlar arayüzde durur, model dokunmaz.
