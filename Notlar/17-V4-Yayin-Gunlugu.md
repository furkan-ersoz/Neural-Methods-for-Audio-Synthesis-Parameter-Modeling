# V4 yayın günlüğü (29 Aralık 2026)

`16-V4-Yayin-Promptu.md` uygulanırken yapılanlar, ölçümler ve kararlar. Çalışma klonu `~/ss-v4-release`, derlemeler `~/ss-v4-release-build`.

## Aşama 0: hazırlık

- Makine: Apple M2, 8 çekirdek (4 + 4), 16 GB, macOS 26.5.2, Xcode 26.3. Boş disk 4,3–4,6 GB (istenen 15 GB değildi).
- GitHub girişi, iki repoya deneme push'u, headless tarayıcı, Emscripten ve site derlemesi denendi, hepsi çalıştı.
- **Yan etki:** `brew install gh emscripten`, `abseil` ve `x265`'i yükseltip eskilerini sildi. Bu, Homebrew'daki `onnxruntime`, `onnx`, `protobuf`, `re2`, `libheif`'i ve kurulu eski SynthV4'ü bozdu. Bu paketler yükseltilerek düzeltildi: onnxruntime 1.26.0 → 1.32.0, onnx 1.21 → 1.24, protobuf 35 → 37.1, re2, libheif 1.19.8 → 1.23.7, aom, libde265. Kalan bozuk paket `mysql/9.3.0`, bu işten önce de bozuktu.

## Aşama 1: temel

`0c1e530` temiz klonda, Release, resmi ONNX Runtime 1.26.0 ile: **46/46 test geçti.** İlk denemede 5 plugin testi yukarıdaki Homebrew bozulması yüzünden kalmıştı.

## Aşama 2: sesler ve gerçek kayıtlar

Araçlar: `evidence/` klasörü ve `Tests/PlayTool.cpp`. 73 dinleme örneği render edildi, yalnızca seviyeleri eşitlendi (−18 LUFS, −1 dBTP). Bazı sessiz Random ve DataGen patch'leri +26,2 dB'ye kadar yükseltildi, sayfada yazılmalı. Seed'ler 1–12, hiçbiri değiştirilmedi.

Çeşitlilik, 500 patch, nota 48, patch çiftleri arası log-mel uzaklık (ortanca, %5–95):

| Kaynak | Ortanca | %5–95 |
|---|---|---|
| 30 factory preset | 16,6 | 6,7–33,1 |
| Random | 20,3 | 9,6–37,1 |
| DataGen | 20,0 | 8,2–35,0 |
| Pad | 12,5 | 6,9–23,1 |
| Lead | 11,4 | 6,3–18,6 |
| Bass | 6,2 | 2,3–14,2 |

Bass, Lead ve Pad kendi içinde preset listesinin tamamından daha benzer; tek bir ses ailesi oldukları için beklenen bu, ama "her seferinde bambaşka" denemez.

Gerçek kayıtlar: plugin'in kendi yolu, 16 aday, log-mel dB, hiçbir ses elenmedi.

| | Bulunan (ort. / ortanca) | Tek aday | Ortalama patch | Rastgele | 16 rastgelenin en iyisi | En iyi rastgeleden yakın |
|---|---|---|---|---|---|---|
| Freesound, 8 ses | 6,27 / 6,01 | 9,25 / 6,19 | 20,99 / 20,35 | 21,13 / 21,10 | 8,29 / 8,99 | 8 / 8 |
| NSynth test, 200 nota | 6,39 / 5,54 | 9,89 / 8,42 | 22,36 / 22,33 | 21,21 / 20,99 | 10,10 / 9,17 | 188 / 200 |
| Kendi seslerimiz, 100 | 5,26 / 4,60 | 7,93 / 6,48 | 19,66 / 19,51 | 21,65 / 21,27 | 10,65 / 10,51 | 96 / 100 |

- Ailelere göre NSynth: mallet 2,28 en iyi, vocal 14,19 en kötü (15/20 kazanıyor).
- **NSynth 16 kHz**, 8 kHz üstü boş. Boş bantlar her patch'e aynı tabanda yakın göründüğü için sayılar 44,1 kHz seslerle birebir karşılaştırılamaz.
- **Nota algılama NSynth'te zayıf:** flute 3/20, mallet 9/20, bass 11/20. Bulunamayınca arama nota 60 ile yapılıyor.
- Freesound seslerinden ikisi (Jumpscare, flüt) rastgele en iyiyi yalnızca 0,4 ve 1,0 dB ile geçiyor.

## Aşama 3: gerçek zamanlılık

Araç: `Tests/RealtimeTrace.cpp`. Ses kartı gibi davranır: bloğu saate göre ister, macOS'un ses thread'lerine verdiği öncelikle çalışır, her bloğun başını ve sonunu ve her thread'in işlemci süresini yazar. Pencere saniyede 30 kez çizilir. M2, 44,1 kHz, durum başına 62 saniye, süreler µs. "Ağır" durum, 16 sesli Sync Scream (en pahalı factory preset).

| | Blok | Bütçe | Ortanca | %99 | En uzun | Geciken |
|---|---|---|---|---|---|---|
| Yalnızca çalma | 64 | 1451 | 40 | 141 | 205 | 0 / 42721 |
| Yalnızca çalma | 128 | 2902 | 68 | 184 | 238 | 0 / 21360 |
| Yalnızca çalma | 256 | 5805 | 164 | 738 | 848 | 0 / 10680 |
| Çalma ve arama | 64 | 1451 | 131 | 624 | 906 | 0 / 42721 |
| Çalma ve arama | 128 | 2902 | 299 | 786 | 946 | 0 / 21360 |
| Çalma ve arama | 256 | 5805 | 578 | 1435 | 2754 | 0 / 10680 |
| 16 ses ve arama | 64 | 1451 | 139 | 264 | 424 | 0 / 42721 |
| 16 ses ve arama | 128 | 2902 | 284 | 488 | 696 | 0 / 21360 |
| 16 ses ve arama | 256 | 5805 | 566 | 1028 | 1618 | 0 / 10680 |

- Aramalar sürerken hesaplanan 88.608 bloğun hiçbiri bütçeyi aşmadı veya geç bitmedi.
- "Çalma ve arama" satırları daha yüksek, ama nedeni arama değil: bulunan patch daha uzun çınlıyor, ses sayısı ortalama 4,8'den 8,7'ye çıkıyor. Filme alınan çalıştırmada ortanca blok aramadan önce 58, arama sırasında 60, yeni patch'ten sonra 204 µs.
- İzlemenin bedeli (128 örnek): izleme kapalıyken ortancalar 72 ve 232, açıkken 68 ve 299 µs. Fark çalıştırmadan çalıştırmaya değişen patch'lerin içinde kalıyor.
- Arama burada 2,9–3,2 saniye, boş makinede ortanca 2,6.
- Video: test programının kendi çizdiği kareler (`film` kipi) ve kaydettiği ses, `evidence/film.py` ile birleştirildi. Ekran kaydı değil. İlk film 14 saniyede üç kez arıyordu; anlatım için tek aramayla yeniden çekildi, tablo eskisiyle aynı.

## Aşama 4: CI

| Tur | Sonuç | Düzeltme |
|---|---|---|
| 1 | Windows: yol 250 karakteri aşıyor. Linux: `-fPIC` yok, macOS koduna bağlı bir test | Kısa derleme klasörü, PIC, `#if JUCE_MAC` |
| 2 | Windows: MSVC'de `__SSE__` tanımlı değil, lambda `pi`'yi göremiyor | İki satır |
| 3 | macOS ve Linux yeşil. Windows: üç plugin testi çöküyor, bellek sayacı testi kalıyor | Test programlarına 8 MB yığın; Windows sayacı `new`/`delete` ile denenir |

Motor testleri üç platformda da eşikler değiştirilmeden geçiyor.

## Aşama 5–7: belgeler, sayfa, ekler

- LICENSE'taki "open-source" sözü çıkarıldı. README, model kartı, sürüm notları ve 5 sayfalık PDF rapor yazıldı (`docs/report/`).
- Sayfa: `portfolio-website` klonunda, `neuroscillator-v4` dalı. Bütün oynatıcılara headless tarayıcıda basıldı, ses çıktığı ve sürenin ilerlediği ölçüldü.
- Tarayıcı synth'i: motor 180 KB WebAssembly. 30 factory preset ve 20 rastgele patch'te yerel motorla karşılaştırıldı (`Web/compare.mjs`): fark ortanca −110 dB, en kötü −27 dB (Random, seed 3). Node'da gerçek zamanın ortalama %1,1'i.
- Siteye arka plan sesiyle çakışmayı önleyen küçük bir ek yapıldı (`music.js`, `play-note.ts`).

## Aşama 8: bağımsız denetim

Yazıları yazmamış ayrı bir ajan sayfayı, README'yi, model kartını, raporu, sürüm notlarını ve taslakları kaynaklarla karşılaştırdı. Sonuç ve süre tablolarındaki bütün değerler doğru çıktı; 35 ifade yanlış, desteksiz veya yanıltıcıydı. Hepsi düzeltildi. Önemlileri:

- Dinleme çiftleri aynı düzeyde değildi, tepe sınırı yüzünden 5 dB'ye kadar ayrılıyordu. `page_data.py` artık çifti birlikte ayarlıyor; ölçülen fark 1 dB'nin altında, yalnızca "Test sound 68" 4 dB.
- "Sesler" (voices) denen zayıf aile, 20 notanın 19'unda tek bir sentetik ses. İnsan sesi ölçülmedi.
- Perde bulucu NSynth'te 200 notanın 132'sinde doğru, 42'sinde yanlış, 26'sında sonuçsuz. Yalnızca flüt sayısı yazılmıştı.
- Filmin ortancaları belgelenmemiş aralıklardandı. Bütün aralıklarla 58, 60 ve 204 µs.
- 2000 klipli deneme yalnızca 1.050 adımdı; "daha çok veri yardım etti" cümlesi çıkarıldı.
- Hiçbir platform DAW'da denenmedi; bu artık macOS satırında da yazıyor.
- Plugin kendini 0.1.0 diye tanıtıyordu, `VERSION 4.0.0` verildi. Ad, bundle ID ve plugin kodu aynı.
- "Kendi yazdığım motor" gibi cümleler tarafsız yazıldı. V4'ün Claude Code ile yazıldığını sayfada söyleyip söylememek Furkan'ın kararı.

## Yayın

- `v4-release` (`3d7381f`) üç platformda yeşil, `main` ileri sarıldı, `v4.0.0` etiketlendi.
- Paketler herkese açık adresten indirildi, `SHA256SUMS` ile karşılaştırıldı. Mac paketi kuruldu: `auval` SUCCEEDED, pluginval 8. düzey SUCCESS, sürüm 4.0.0.
- Site `446b467` ile yayında. 390, 768 ve 1440 px'te taşma ve konsol hatası yok; bütün oynatıcılar canlı sayfada denendi.
