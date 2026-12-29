# V4 yayın raporu, 29 Aralık 2026

## 1. Yayında
- Sayfa: https://furkanersoz.com/projects/neural-synth-sound-matching/
- Sürüm: https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling/releases/tag/v4.0.0 (macOS, Windows, Linux)
- Rapor: https://furkanersoz.com/neuroscillator/neuroscillator-v4-report.pdf
- `main` ve `v4.0.0` aynı test edilmiş commit'te (`3d7381f`). Üç paket indirildi, SHA-256 değerleri tutuyor. Canlıda 197 bağlantı ve medya dosyası açılıyor.

## 2. Gerçek kayıtlarda
Sekiz Freesound sesinin sekizinde ve 200 NSynth notasının 188'inde 16 rastgele patch'in en iyisini geçti (6,27'ye 8,29 dB ve 6,39'a 10,10 dB), ama üç Freesound sesinde fark 1 dB'nin altında ve kendi synth'inin seslerinde en yakın eğitim klibini aramaktan belirgin iyi değil.

## 3. Doğrulanmayanlar
- Hiçbir platform DAW'da denenmedi. Testler otomatik; ekran ve fare izni yoktu.
- Zamanlama yalnızca bu M2'de, bir test programıyla ölçüldü. CI makinelerinde bir arama 4–9 saniye sürdü.
- Dinleme testi yapılmadı. İnsan sesi ölçülmedi.
- Intel Mac paketi yok: ONNX Runtime 1.24.1'den beri Intel Mac dosyası yayınlamıyor.
- Paketler Apple'da notarize edilmedi, Windows'ta imzalı değil. Demo videosu bağlantısı boş.

## 4. Senin kararların
- **Kodun yazarı:** Sayfa V4'ün Claude Code ile yazıldığını söylemiyor. "Kendi yazdığım motor" cümlesini tarafsız yaptım, ama "I built the instrument first", "I measured" gibi cümleler duruyor. İşveren okuyacağı için bir cümle eklemeni öneririm.
- **JUCE:** Starter ücretsiz, son 12 ayda gelir ve fon 20.000 doların altındaysa. Kapalı kaynak dağıttığın sürece lisans gerekir. Üstünde Indie: ayda 40 veya tek sefer 800 dolar, 300.000 dolara kadar.
- **Müzik:** LICENSE şu an ticari kullanıma izin vermiyor. Synth'le yapılan müziğin satılıp satılamayacağını açıkça yazmalısın.

## 5. Elle denenecekler, sırayla
Yayınlanan sürüm bu Mac'te kurulu (AU ve VST3, 4.0.0).
1. Cubase: plugin'leri yeniden tara, SynthV4'ü aç, çal, projeyi kaydedip yeniden aç.
2. Bir AU host'ta (Logic veya GarageBand) aynısı.
3. Target sound'a tek notalı kısa bir ses bırak, arama sürerken çal.

## 6. T7'deki repoyu güncellemek
T7'ye dokunmadım. Bu komut önce yedek dal açar; takip edilmeyen dosyaların yerinde kalır:

```bash
cd "/Volumes/T7 Shield/engineeringProjects/SS" && git branch yedek-2026-12-29 && git fetch origin main && git merge --ff-only FETCH_HEAD
```

T7'nin bağlantısı gece kısa bir süre koptu, sonra geri geldi. Git'in `._pack-` uyarıları macOS'un T7'ye yazdığı yan dosyalardan.

## 7. Silinebilecekler
Diskte 2 GB kaldı. Hiçbirini silmedim.
- `~/ss-v4-release-build` 3,2 GB: `release` 751 MB, `pkg` 651, `portfolio-website` 345, `base` 307, `backup` 217 (içinde senin eski AU'n var), `rt` 208, `match` 207, `dist` 194, `ort` 155, `site-audio` 136.
- `~/ss-v4-release` 296 MB: her şey GitHub'da.

## Yan etkiler
- `brew install gh emscripten`, abseil ve x265'i yükseltti; onnxruntime 1.32.0, onnx 1.24, protobuf 37.1, libheif 1.23.7, aom ve libde265 de yükseldi. `mysql` 9.3.0 önceden bozuktu.
- `~/engineeringProjects/portfolio-website` klasörüne dokunmadım; `easymakam-page` dalında başka iş var. Devam etmeden önce `main`'i çek.
- GitHub girişi hâlâ açık. Kapatmak için `gh auth logout -h github.com`; tamamen iptal için GitHub, Settings, Applications, Authorized OAuth Apps, GitHub CLI, Revoke.
- Tanıtım taslakları: `Notlar/18-Tanitim-Taslaklari.md`. Hiçbiri gönderilmedi.
