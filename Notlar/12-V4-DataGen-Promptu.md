# Claude Code: SynthV4 veri üretici

**Oturum adı:** `SynthV4 DataGen`
**Klasör:** SS, yerel oturum
**Model:** Opus 5.6, effort `high`
**Önkoşul:** Random modülünün değişiklikleri önceki oturumda commit edilmiş olmalı.

Aşağıdaki metni olduğu gibi yapıştır.

---

Bu oturumun adı "SynthV4 DataGen". Amaç: SynthV4 için komut satırından çalışan, test edilmiş bir veri üretici yazmak. Model ve eğitim kodu bu işin parçası değil. Eski `DataGenerator/` klasörü V3'e bağlı; ona dokunma, yenisini `synths/SynthV4/DataGen/` altında yaz.

Önce şunları oku: `Notlar/08-V4-Motor-Plani.md`, `Notlar/10-Model-Plani-Sonra.md`, `Notlar/11-V4-Kararlar.md`, `Notlar/03-AI-Modelleri.md` (yalnızca K1–K10: V3'ün veri hataları, hiçbirini tekrarlama) ve `synths/SynthV4/Random/`.

`git status` temiz değilse dur ve bana sor. Temizse `v4-engine` üzerinden `v4-datagen` dalını aç. Kod yazmadan önce kısa bir plan göster: dosyalar, kayıt biçimi, komut satırı seçenekleri. Onayımı bekle.

Bir klip nasıl üretilir:
- Patch, `Random/Characters` içindeki `draw()` ile çekilir, varsayılan karakter `dataGen`. Örnekleme kuralını kopyalama.
- Nota MIDI 24–84 arası düzgün, nota süresi 0,2–3,0 s arası düzgün, velocity sabit 100. Çalma kontrolleri varsayılanda kalır.
- Klip 4,0 s, 44,1 kHz. Kanal sayısı `--channels mono|stereo` ile seçilir, varsayılan mono. Mono, sol ve sağın ortalamasıdır. Motorun bildirdiği gecikme baştan atılır, nota 0. örnekte başlar. Klip uzunluğu hiçbir parametreye bağlı olmaz.
- Her klipten önce motor tamamen sıfırlanır; önceki klipten hiçbir iz kalmaz.
- Sessizlik kontrolü klibin kendisinde yapılır: mono karışımda en gür 400 ms'nin RMS'i −50 dBFS altındaysa patch, nota ve süre birlikte yeniden çekilir. Kontrol iki modda da aynıdır, böylece aynı seed mono ve stereo sette aynı patch'leri verir. Kısık ama duyulan klip atılmaz.
- Klip tepe −1 dBFS olacak şekilde yükseltilip 16 bit kaydedilir. Stereo'da iki kanala aynı kazanç uygulanır. Uygulanan kazanç etikete yazılır.

Kayıt biçimi:
- Klip başına ayrı dosya yok. 1000 kliplik parçalar: ses için ham int16 (klip, kanal, örnek), etiketler için ayrı bir ikili dosya. NumPy memmap ile doğrudan okunabilsin.
- Etikette: 47 parametrenin gerçek birimdeki değeri, 0–1 knob değeri, seçimlerin indeksi, nota, süre, kazanç, elenen aday sayısı, klibin seed'i.
- `manifest.json`: parametre sırası, şema sürümü ve özeti, git commit'i, kanal sayısı, karakter, ana seed, klip sayısı, bütün ayarlar. Şema özeti uyuşmazsa okuyucu hata versin.

Çalışma biçimi:
- Her klibin seed'i ana seed ile klip numarasından türetilir. Aynı makinede sonuç thread sayısından bağımsız ve bit bit aynı olur; ilk 10 bin klip, 100 binlik setin ilk 10 biniyle aynıdır.
- Çok çekirdekli çalışır. Yarıda kesilirse aynı komutla kaldığı parçadan devam eder. Yarım parça geçerli sayılmaz.
- Başlamadan gereken alanı hesaplar, disk yetmiyorsa başlamaz. Çıktı klasörü zorunlu bir seçenektir, repo içine yazmaz.
- `--wav N` seçeneği ilk N klibi dinlemem için WAV olarak da yazar.

Yanında iki küçük Python dosyası (yalnızca NumPy ve matplotlib):
- `reader.py`: bir klibi ve etiketini döndürür. Stereo seti istenirse mono karışım olarak da okur.
- `report.py`: her parametrenin dağılımı, modül açık olma oranları, nota dağılımı, seviye dağılımı, elenme oranı ve elenenlerin nedenleri. Tek sayfalık bir özet ve grafik çıkarır.

Testler:
- Etiketteki patch, nota ve süre motorda yeniden çalınınca aynı ses çıkar.
- 1 ve 8 thread aynı dosyaları üretir. Kesilip devam edilen üretim, kesintisiz olanla aynıdır.
- Klip sırası sonucu değiştirmez (önceki klibin kuyruğu sızmaz).
- Hiçbir klip sessiz, NaN veya kırpılmış değildir.
- Aynı seed ile üretilen mono ve stereo setlerin etiketleri kazanç dışında aynıdır; stereo'nun ortalaması, kazanç geri alınınca mono ile yuvarlama hatası içinde eşleşir.
- C++ ile yazılan etiket Python'da birebir okunur.
- Motorun mevcut testleri geçmeye devam eder; motorun sesi `v4-engine-1.0` ile aynı kalır.

Linux: Veri RunPod'da üretilecek. Motor şu an GCC ile derlenmiyor: `WavetableBank.h` ve `Reverb.h` `size_t` için `<cstddef>` istiyor. `Tests/TestMain.cpp` içindeki bellek sayacı yalnızca macOS'ta çalışıyor. `EffectTests.cpp` içindeki `Delay.movingTheTimeDoesNotClick` son blokta dizinin 8 örnek dışını okuyor. Bunları düzelt. Motor ve üretici JUCE olmadan derlenebilsin. Makinemde OrbStack var; Linux derlemesini ve testleri onunla doğrula, çalışmıyorsa bana söyle. RunPod için derleyip üretimi başlatan kısa bir script ekle.

Kurallar:
- 1000 klibe kadar üretimi ve derlemeleri sormadan çalıştırabilirsin. Daha büyük üretim, silme, yeniden adlandırma için sor. Push yapma.
- Bir test geçmiyorsa sınırı gevşetme, nedenini söyle.
- Verdiğin kararları `Notlar/11-V4-Kararlar.md` dosyasına yeni bir başlıkla ekle.
- `v4-datagen` dalına anlamlı adımlarda commit at.

Bitince bana ver: 1000 kliplik deneme setinin raporu, dinlemem için 20 WAV, klip/saniye hızı, 10 bin ve 100 bin klip için süre ve disk tahmini (mono ve stereo ayrı). Büyük üretimi başlatma.
