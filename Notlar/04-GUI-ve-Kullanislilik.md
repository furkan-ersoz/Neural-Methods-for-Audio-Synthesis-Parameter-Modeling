# Arayüz ve kullanışlılık

## Bugünkü arayüzde hatalar

| # | Sorun | Kanıt |
|---|---|---|
| G1 | **Pitch Coarse ve Semitone Ofs knob'ları bozuk.** Parametre 0–48 bekliyor, knob 0–1'e zorlanıyor (`FrameSection.cpp:163`). Knob'u çevirince perde −24 veya −23'e gider, modelden gelen değerlerin çoğu +24 görünür. | Kodda görüldü |
| G2 | **Pencere içeriği sığmıyor.** 900×740 açılışta gereken yükseklik yaklaşık 950 px. Reverb ve Delay ekranın dışında kalıyor, kaydırma yok. | Kodda görüldü |
| G3 | **DAW'da model büyük olasılıkla yüklenmez.** Model, plugin'in üst klasörlerinde proje dizini aranarak bulunuyor (`PluginProcessor.cpp:153`). Plug-ins klasöründen çalışınca bulunmaz. | Kodda görüldü |
| G4 | "Done — …" yazısı bozuk karakterle çıkıyor (ekran görüntüsünde de var). | Görüldü |
| G5 | Randomise sonrası tam sayı ve kategorik değerler 6 basamakla sınırlı (`categoricalSteps`). | Kodda görüldü |
| G6 | Değerler 0,00–1,00. Hz, ms, dB yok. | Görüldü |

## Konsept görsel ("Synth İlerdeki GUI") uygulanabilir mi?

Görünüm JUCE'de yapılabilir, ama aynen yapılmamalı.

**Korunacaklar:** ortada ses girişi ve dalga formu, her modülde canlı küçük ekran (zarf, filtre eğrisi, LFO şekli), modül renkleri.

**Değişecekler:**
- Kablolar patch yapılabildiğini düşündürüyor, oysa yönlendirme sabit. Yerine sinyal sırasını gösteren sade bir akış.
- Transients, Spectrum, Tonality simgelerinin karşılığı yok. Çalışmayan gösterge koymayalım.
- Görselde tekrar eden ve yanlış yazılmış etiketler var (iki PAN, "DELND"). Şablon değil, ilham olarak kullanılmalı.
- 70 knob aynı anda görünmemeli.

## Önerilen ekran düzeni

1. **Eşleştir** (açılış): ses bırak, bölge seç, tespit edilen notayı gör. İlerleme çubuğu, 3–4 aday sonuç, hedef/sonuç A-B düğmesi, yakınlık puanı.
2. **Düzenle:** modüller sinyal sırasıyla, canlı ekranlar, gerçek birimler. Modelin bulduğu değerler işaretli, istenen parametre kilitlenebilir.
3. **Makro:** 4–8 knob (parlaklık, sertlik, hareket, alan) ve preset listesi.

Teknik öneri: JUCE'nin kendi bileşenleri ve özel LookAndFeel. WebView daha hızlı tasarım verir ama her platformda ek bağımlılık getirir.

## Vaat gerçekçi mi?

**Bugün hayır.** Bulunan patch hedeften ortalama 11,4 dB uzakta, rastgele patch 14,1 dB. **Düzeltmeler ve aramayla evet, sınırlarıyla:**

| Hedef ses | Beklenti |
|---|---|
| Tek notalık synth sesi (bas, lead, pad, pluck) | Gerçekçi, ilk hedef bu olmalı |
| Eski kayıttan ayrılmış synth partisi | Olası. Stem ayırma izi ve efektler zorlaştırır |
| Akustik enstrüman, vokal | Yalnızca tını benzerliği |
| Davul, akor, bütün miks | Kapsam dışı bırakılmalı |

**Rakipler var:** Synplant 2 (Genopatch) ses dosyasından kendi patch'ini üretiyor. Replicate (MicroMusic) sesten Vital ve Serum preset'i çıkarıyor. "Sesten patch" tek başına yeni değil.

Farklılaşma için en güçlü alan senin asıl fikrin: **eski kayıttan sample seç → stem ayır → düzenlenebilir, klasik bir synth patch'i al.** Hepsi yerelde, bütün parametreler açık.

Telif notu: Yeniden sentez, kaydın kendisini kullanmamanı sağlar. Melodi veya beste ayrı bir konu. Hukuki görüş değildir, "telif derdi yok" diye pazarlamadan önce bir uzmana sorulmalı.
