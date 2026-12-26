# Claude Code: SynthV4 eğitim hattı

**Oturum adı:** `SynthV4 Egitim`
**Klasör:** SS, yerel oturum
**Model:** Opus 5.6, effort `high`
**Önkoşul:** DataGen oturumu bitmiş ve değişiklikleri commit edilmiş olmalı. İki oturum aynı klasörde aynı anda çalışmasın.

Aşağıdaki metni olduğu gibi yapıştır.

---

Bu oturumun adı "SynthV4 Egitim". Amaç: SynthV4 DataGen'in ürettiği seti doğrudan okuyan, RunPod'da eğitilecek bir Python hattı yazmak. Hat bir sesten 47 parametreyi bulan iki model eğitir (regresyon ve flow matching), sonucu gerçek motorda çalarak ölçer ve ONNX olarak dışa aktarır. Plugin'e bağlamak bu işin parçası değil. Kod `ml/` altında, sıfırdan yazılır; `NeuralNetworks/` ve `DataGenerator/` V3'e ait, onlara dokunma ve kodlarını taşıma.

Önce oku: `Notlar/10-Model-Plani-Sonra.md`, `Notlar/11-V4-Kararlar.md`, `Notlar/03-AI-Modelleri.md` (yalnızca V3 hataları, tekrarlama), `synths/SynthV4/schema/synth_v4.json`, `synths/SynthV4/DataGen/` (özellikle `reader.py`, `Clip.h`), `synths/SynthV4/Random/Characters.cpp`. Bu promptla güncel kod çelişirse kod doğrudur, farkı bana söyle.

`git status` içinde takip edilen değişmiş dosya varsa dur ve sor. Yoksa `v4-datagen` üzerinden `v4-egitim` dalını aç. Kod yazmadan önce kısa plan göster: dosyalar, modelin girdi ve çıktı şekilleri, komutlar. Onayımı bekle.

## 1. Veri
- Set `DataGen/reader.py` ile okunur. Okuyucuyu kopyalama, manifest ve şema kontrolünü atlama. Parametre adı, sırası ve seçim sayıları manifest ve şemadan gelir, elle yazılmaz.
- Eğitim, doğrulama ve test ayrı ana seed'lerle üretilmiş ayrı klasörlerdir. İkisinin seed'i aynıysa hata ver.
- `--limit N` setin ilk N klibini kullanır. 10 bin, 30 bin ve 100 binlik öğrenme eğrisi böyle çıkacak.
- Kanal sayısı ayardır: `channels: 1` veya `2`, varsayılan 1. Stereo set mono da okunabilir. Mono sete 2 istenirse hata ver.

## 2. Spektrogram
- Log-mel tek bir PyTorch modülüdür ve her yerde o kullanılır: hazırlama, eğitim, ölçüm, ONNX. V3'te plugin ile eğitimin mel'i farklıydı; bir daha olmasın.
- Başlangıç ayarı: 44,1 kHz, n_fft 2048, hop 441, 128 bant, 30–20000 Hz, dB ölçeği, sabit alt sınır. Ayarlar config'den gelir. Ortalama ve standart sapma yalnızca eğitim setinden hesaplanır ve checkpoint'e yazılır.
- `prepare_mel` komutu bütün seti paralel çevirir: GPU varsa büyük gruplar halinde, yoksa çok çekirdekte. Çıktı float16, veri setiyle aynı parça düzeninde, memmap ile okunur.
- Yarıda kesilirse kaldığı parçadan devam eder. Mel ayarı veya veri manifesti değiştiyse eski mel'i kabul etmez. Başlamadan disk alanını kontrol eder.
- `mel: cached | live` seçeneği olsun: hazır mel'i oku ya da GPU'da anında hesapla. İkisi float16 yuvarlaması dışında aynı sonucu verir.

## 3. Modelin gördüğü ve ürettiği
- **Girdi:** ses ve çalınan MIDI notası. Nota bilinmezse nota ile Coarse birbirinden ayrılamaz. Plugin notayı zaten algılıyor, algılayamazsa 60 verecek.
- **Çıktı:** 47 parametre ve nota süresi. Süre, adayı motorda çalmak için gerekli.
- Sürekli parametreler etiketteki 0–1 knob değerinden −1..1 aralığına çevrilir. Seçimler ve iki Coarse parametresi kategoriktir. Coarse 49 sınıf olur, çünkü yarım sesler arasında ortalama almak anlamsız.
- Kapanabilen modüller (B, noise, env 2, LFO 1–2, delay, reverb) için etiketten türetilen açık/kapalı çıktısı ekle. Model "kapalı" derse seviye veya miktar tam kapalı değere çekilir; "neredeyse sıfır" değerler sesi kirletmesin.
- **Etkisiz parametreler:** kuralları motor kodundan çıkar (kapalı modül, kapalı warp, kapalı filtre). İstisna: A FM kullanıyorsa B kapalıyken de B'nin bazı ayarları duyulur.
  - Regresyonda etkisiz parametre kayba girmez.
  - Flow matching'de etkisiz parametrenin hedefi şemadaki varsayılan değerdir ve kayba girer. Kayıptan çıkarılırsa model bu girdileri eğitimde ve kullanımda farklı görür.
- Bu dönüşümün iki yönü tek dosyada dursun: etiket → model, model → 47 gerçek değer.

## 4. Modeller
- **Ortak kodlayıcı:** log-mel yamaları üzerinde küçük bir transformer. Giriş kısmı değiştirilebilir olsun; ileride aynı arayüzle 44,1 kHz ham dalga CNN takılacak. Onu şimdi yazma.
- **Regresyon:** kodlayıcı ve basit çıkışlar. Kategorikte cross-entropy, süreklide L1.
- **Flow matching:** aynı kodlayıcı. Üstünde her parametre için bir token taşıyan, zaman koşullu (AdaLN) ve sese cross-attention ile bakan bir transformer. Kategorikler one-hot vektör olarak akar. Gürültüden veriye düz yol, hız tahmini, MSE. Kayıp parametre başına dengelenir, 49 sınıflı Coarse diğerlerini bastırmasın.
- Guidance için eğitimde ses koşulu %10 olasılıkla düşürülür. Ağırlıkların EMA'sı tutulur, ölçüm ve export EMA ile yapılır. Örnekleme adım sayısı ve guidance gücü ayardır.
- Toplam yaklaşık 15 milyon parametre. Flow matching makalesinin (arXiv 2506.07199) kodunun lisansı belirtilmemiş: yöntemi kullan, kodu kopyalama.

## 5. Eğitim
- CUDA, MPS ve CPU'da aynı kod çalışır. RunPod'da tek GPU hedefleniyor: CUDA'da bf16 ve `torch.compile`, ikisi de kapatılabilir.
- Config dosyası ve komut satırından değiştirme. Her çalışma kendi klasörüne config, git commit'i, veri manifesti, CSV günlük ve grafik yazar. Zorunlu bir dış servis olmasın.
- Son ve en iyi checkpoint güvenli yazılır (önce geçici ad). `--resume` optimizer, EMA, adım ve rastgelelik durumuyla kaldığı yerden sürer.
- `benchmark` komutu 5 dakikadan kısa sürede klip/saniye, bellek, GPU'nun veri bekleme oranı ve verilen adım sayısı için süre tahmini verir. Veri bekleniyorsa bunu açıkça yaz.

## 6. Gerçek motorda ölçüm
- Python'un verdiği patch, nota, süre ve nota seed'i listesini çok çekirdekte çalıp int16 ses yazan küçük bir C++ programı ekle: `synths/SynthV4/Render/`. Sesi DataGen ile aynı yoldan üretir. Çalma kodunu kopyalama; DataGen'den ortak bir fonksiyon çıkarman gerekirse planında söyle.
- Test klipleri üzerinde ölçülenler: çok çözünürlüklü spektral uzaklık, log-mel uzaklığı (dB), sürekli parametrelerde R² ve MAE, kategoriklerde doğruluk ve dengeli doğruluk. Etkisiz parametreler parametre ölçümlerine girmez.
- Flow matching için 1 aday ve 16 adaydan hedefe en yakını ayrı raporlanır. Seçim yalnızca hedef sesle yapılır, etikete bakmaz.
- Karşılaştırma çizgileri: rastgele patch, eğitim setinin ortalama patch'i, mel uzayında en yakın eğitim klibi, doğru etiketin farklı nota seed'iyle yeniden çalınması (ulaşılabilecek en iyi sonuç).
- İki nota koşulu ayrı ölçülür: çalınan gerçek nota ve plugin'deki duruma benzeyen, duyulan perde (nota + A Coarse, 24–84 aralığına oktavla getirilmiş).
- Rapor tek sayfa olsun. En iyi, orta ve en kötü örneklerden 10'ar klip için hedef ve tahmini WAV yazsın; kulakla dinleyeceğim.

## 7. ONNX
- **Regresyon:** tek dosya.
- **Flow matching, üç dosya:**
  - `encoder.onnx`: ses ve nota → ses özeti. Mel hesabı bu dosyanın içindedir, plugin'e C++ mel yazılmayacak.
  - `flow_step.onnx`: gürültülü parametreler, zaman, ses özeti → hız. Adım döngüsü plugin'de döner, böylece arayüz her adımı canlı gösterebilir. Guidance için koşulsuz özet de dışa aktarılır. Aday sayısı değişken boyuttur.
  - `decode.onnx`: son durum → 47 gerçek değer ve nota süresi.
- Yanında `model.json`: şema özeti, parametre sırası, tensör adları ve şekilleri, örnekleme hızı, klip uzunluğu, mel ayarı, adım sayısı, zaman çizelgesi, guidance ve plugin'in sesi modele vermeden önce yapacağı işlem (44,1 kHz, kanal, sesin başlangıcına hizalama, −1 dBFS tepe, 4 s'ye tamamlama veya kesme).
- Opset, eski plugin'lerin CMake'te bağlandığı ONNX Runtime sürümünün desteklediği bir değer olsun. O sürümü bul, raporda yaz; testleri aynı sürümle çalıştır, bu mümkün değilse söyle.
- Aynı ses ve aynı başlangıç gürültüsüyle PyTorch ve ONNX Runtime'ın sonuçları karşılaştırılır. Test tek adımı da, bütün örneklemeyi de kapsar. CPU'da 16 adaylık bir aramanın süresini ölç.

## 8. RunPod
- `ml/runpod.sh` şu adımları ayrı ayrı veya arka arkaya çalıştırır: kurulum ve GPU kontrolü, veri üretimi (`DataGen/runpod.sh` ile), mel hazırlama, benchmark, eğitim, ölçüm, export.
- Kesilirse aynı komut kaldığı yerden sürer. Her şey `/workspace` altına yazılır. Hazır PyTorch kurulumunun üstüne başka sürüm kurmaz. SSH kopsa da eğitim sürer.
- Bitince pod'u durdurma seçeneği olsun, varsayılan kapalı. Durdurmadan önce sonuçların kalıcı diskte olduğunu doğrular. Script'e anahtar veya şifre yazma.
- `ml/README.md`: önerilen pod ayarı, 10 bin klip deneme komutları, 100 bin klip komutları, sonuçları Mac'e indirme, gereken disk alanı. Kısa ve kopyalanabilir.

## 9. Testler
- Etiket → model → gerçek değer dönüşümü bütün parametrelerde geri döner; sıra ve seçim sayıları şemayla aynıdır.
- **Etkisiz parametre testi:** etkisiz sayılan parametreler rastgele değiştirilip motorda çalınınca ses bit bit aynı kalır. A'nın FM kullandığı ve B'nin kapalı olduğu klipler ayrıca sınanır.
- Render programı bir DataGen klibini etiketinden yeniden üretince aynı ses çıkar.
- Mel, aynı ayarla librosa sonucuyla eşleşir. Hazır ve anlık mel eşleşir. Yarım kalan mel üretimi doğru sürer.
- Kesilip `--resume` edilen eğitim CPU'da kesintisiz olanla aynı sonucu verir.
- Flow örnekleyici, cevabı bilinen küçük bir dağılımı doğru üretir.
- **Ezber testi:** iki model de 64 klibi ezberler. Flow'un ürettiği patch motorda çalınınca hedefe, rastgele patch'ten açıkça yakın olur.
- ONNX ile PyTorch eşleşir. Mevcut motor ve DataGen testleri geçmeye devam eder.

## Kurallar
- Mac'te en fazla 1000 klip üretimi, derleme, testler ve en fazla 10 dakikalık ezber veya hız denemesi için sormana gerek yok. Daha uzun eğitim, daha büyük üretim, silme ve yeniden adlandırma için sor. RunPod'da pod açma, push yapma.
- T7 diskinde yaklaşık 17 GB boş yer var ve disk exFAT. Python ortamını, veri setini, mel'i ve checkpoint'leri repo dışında, Mac'in kendi diskinde tut. Bu dosyaları ve `.onnx` çıktılarını commit etme.
- Bir test geçmiyorsa sınırı gevşetme, nedenini söyle. Çalıştırmadığın şeyi (özellikle CUDA ve RunPod) "çalışıyor" diye yazma, doğrulanmadı de.
- Kod küçük ve okunur kalsın. Kullanılmayan seçenek ve ileride lazım olur diye yazılmış kod olmasın.
- Kararlarını `Notlar/11-V4-Kararlar.md` dosyasına "G. Eğitim hattı" başlığıyla ekle. `v4-egitim` dalına anlamlı adımlarda commit at.

Sırayla ilerle ve her aşamanın sonunda bana kısa sonuç ver: (1) veri, mel ve render, (2) regresyon ve ölçüm, (3) flow matching, (4) ONNX, (5) RunPod.

Bitince ver: test sonuçları, ezber testinin raporu ve dinlemem için WAV'ları, ONNX boyutları ve CPU süresi, Mac'teki klip/saniye hızı, RunPod'da 10 bin kliplik ilk deneme için kopyalanabilir komutlar, doğrulanmayanların listesi.
