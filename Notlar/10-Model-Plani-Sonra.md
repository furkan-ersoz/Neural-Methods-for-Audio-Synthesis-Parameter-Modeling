# Model planı (sonraki aşama)

Eğitim hattının Code promptu: [13](13-V4-Egitim-Promptu.md). Asıl eğitim RunPod'da yapılacak.

**Karar (26 Aralık 2026, Furkan onayladı):** Asıl aday flow matching. Kulak olarak log-mel ana aday, ham dalga CNN rakip. Door ve frame modelleri yok, bütün parametreler tek modelden çıkar.

Deneme sırası:
1. **Regresyon:** log-mel kodlayıcı, tek cevap. Hattı doğrular, karşılaştırma çizgisi olur.
2. **Flow matching:** aynı kodlayıcı, üstünde parametreleri üreten akış modeli. Bir ses için 16 aday üretilir, motorda çalınır, hedefe en yakını seçilir.
3. **Ham dalga kulağı:** kazananın üstünde, 44,1 kHz ham dalgadan öğrenen 1D CNN. Modelin kalanı aynı kalır. MERT'in kendisi kullanılmaz.
4. **JDF'e genişletme:** gerçek kayıtlarda zayıf kalırsa, etiketsiz gerçek seslerle.

Kaynaklar: flow matching (arXiv 2506.07199, kodu açık, sayfasında lisans yazmıyor: kopyalamadan kendimiz yazarız), JDF (2609.29320), Synth-JEPA (2609.31024).

Öğrenme eğrisi: 10 bin, 30 bin, 100 bin ses, aynı test seti (ayrı seed). Hata düşmeye devam ederse eğitim sırasında anında üretime geçilir.

- Veri: knob değerleri düzgün dağılımdan, notalar C1–C6, velocity sabit (yalnızca gürlüğü değiştiriyor), sabit 4 s klip, ara render yok. Başlangıç 100 bin ses.
- **Sessiz patch'ler** (Furkan'ın kararı, 26 Aralık 2026; üretici: `synths/SynthV4/DataGen/`):
  - Üretici plugin'dekiyle aynı `draw(Character::dataGen, rng)` fonksiyonunu kullanır (`synths/SynthV4/Random/Characters.cpp`).
  - Seslilik kontrolü sabit bir notayla değil, kaydedilecek klibin kendisinde, gerçek nota ve nota süresiyle yapılır. Bu yüzden `Randomiser::make()` ve `loudness()` kullanılmaz: onlar sabit 57 notasını 0,6 sn, efektsiz ve attack'ı en çok 5 ms'ye indirerek dinler.
  - Klip sessizse patch, nota ve nota süresi birlikte yeniden çekilir. Yalnızca birini değiştirmek dağılımı kaydırır.
  - Kaç adayın elendiği üretim raporuna yazılır.
  - Eşik: klibin en gür 400 ms'sinin RMS'i −50 dBFS altındaysa sessizdir. Üreticinin tam tarifi: [12](12-V4-DataGen-Promptu.md).
- Kategorik cross-entropy, sürekli L1. Etkisiz parametre regresyonda kayba girmez; flow matching'de hedefi varsayılan değerdir (nedeni 13'te).
- A ve B yer değişince aynı ses çıkabilir. FM kapalıyken A her zaman daha gür olan olur.
- Değerlendirme plugin koşulunda: ses farkı, R², temel çizgiler.
- Eski `sequenced_*.py` ve model011/012 kullanılmayacak, yeni ve küçük bir `ml/` hattı yazılacak.
- Beklemedeki fikirler: motorla arama, hedefin gölgesi, kilitle ve yeniden ara, aday haritası, katman katman dinleme.
