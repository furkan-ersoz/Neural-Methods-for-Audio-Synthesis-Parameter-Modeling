# Claude Code: SynthV4 motoru

**Oturum adı:** `SynthV4 Motor`
**Klasör:** SS, yerel oturum
**Model:** Opus 5.6, effort `high`

Aşağıdaki çizginin altını olduğu gibi yapıştır.

---

Bu oturumun adı "SynthV4 Motor". Amaç: SynthV4 ses motorunu ve testlerini baştan yazmak. Arayüz, veri üretimi ve model eğitimi bu işin parçası değil.

Önce `Notlar/08-V4-Motor-Plani.md` ve `Notlar/02-Synth-Engine-ve-MIDI.md` dosyalarını oku. Geçerli kaynak 08. 02, V3'ün hatalarını anlatıyor; V4 bunların hiçbirini tekrarlamamalı.

**Kod yazmadan önce** bana şunları göster ve onayımı bekle: 47 parametrenin tablosu (birim, aralık, eğri, varsayılan), 8 wavetable'ın listesi, sınıf yapısı.

Sonra şu aşamaları sırayla yap. Her aşamada önce 08'deki testleri yaz, sonra kodu. Aşama bitince testleri çalıştır, sonucu kısaca raporla, 08'deki "Durum" listesini güncelle, `v4-engine` dalına commit at ve devam etmek için onayımı bekle.

- **A. Zemin:** Commit edilmemiş V3 değişikliklerini özetle, onayımla commit et, `arsiv-v3` etiketini koy, `v4-engine` dalını aç. `synths/SynthV4/schema/synth_v4.json` dosyasını yaz ve C++ parametre tablosunu ondan üret. Motor, test ve plugin hedeflerini kur. Plugin şimdilik JUCE'nin hazır parametre ekranını kullansın; VST3, AU ve Standalone. Plugin kodu V1–V3'ten farklı olsun. V1–V3, şablon ve DataGenerator derlemesini kapalı bir CMake seçeneğine al, dosyalarını silme veya değiştirme. `CLAUDE.md` içindeki vault bağlantısını `Notlar/00-Genel-Durum.md` yap.
- **B1. Osilatör:** wavetable üretimi, bant sınırlama, unison, warp, FM, örnekleme artırma.
- **B2.** noise, mikser, filtre.
- **B3.** zarflar, LFO, modülasyon hedefleri.
- **B4. Sesler ve MIDI:** 16 ses polifoni, voice stealing, velocity, sustain pedalı, pitch bend, mod wheel, CC120/123.
- **B5.** delay, reverb, limiter, dayanıklılık testleri, ekranlar için kilitsiz durum çıktısı.

Kesin istekler:
- Her osilatörün ve noise'un seviyesi karışımdan önce uygulanır. A level 0 iken A hiç duyulmaz.
- Akorlar eksiksiz çalar. Kayıp veya takılı nota olmaz.
- Release, hızlı tekrar basma ve voice stealing tık üretmez.
- Noise kırpılmaz, dB ölçekli çalışır, varsayılan olarak kapalıdır, filtreden ve zarftan geçer.
- Aliasing 08'deki sınırların altında kalır.
- Varsayılan patch açık ve temiz duyulur.

Kurallar:
- V3 motorundan kod kopyalama.
- Ses thread'inde bellek ayırma, kilit, dosya işlemi ve metin araması olmasın.
- Bir test geçmiyorsa sınırı gevşetme, bana nedenini söyle.
- V4 derlemeleri, testleri ve kısa test sesleri 30 saniyeyi aşsa da sormadan çalışabilir. Silme, yeniden adlandırma, veri üretimi ve eğitim için yine sor. Push yapma.
- Her B aşamasında dinleyebileceğim 3–5 kısa WAV üret, yerini söyle. WAV'ları commit etme.

Bütün iş bittiğinde: testlerin hepsi geçiyor, plugin Standalone açılıyor ve ben Cubase'de çalıp dinlemeye hazırım.

---

## Oturum uzarsa
Aynı adla yeni bir oturum aç ve şunu yaz: "`Notlar/08-V4-Motor-Plani.md` ve `Notlar/09-V4-Code-Promptu.md` dosyalarını oku. Durum listesindeki ilk bitmemiş aşamadan, aynı kurallarla devam et."

Arayüz promptu, motor dinlenip onaylandıktan sonra yazılacak.
