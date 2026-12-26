# Model planı (sonraki aşama)

Şu an kapsam dışı. Motor dondurulup arayüz bittikten sonra ele alınacak.

- İlk deneme: bütün parametreleri tek seferde tahmin eden tek model. Door ve frame modelleri yok.
- **Girdi: ham dalga formu.** Spektrograma çevirmeden, öğrenilen 1D CNN katmanlarıyla özellik çıkarılır, üstüne transformer gelir. MERT'in kendisi kullanılmayacak, yalnızca bu yaklaşım. 44,1 kHz'de kendi verimizle eğitilir.
- Karşılaştırma için aynı veriyle log-mel'li bir kontrol modeli.
- Veri: knob değerleri düzgün dağılımdan, notalar C1–C6, velocity sabit (yalnızca gürlüğü değiştiriyor), sabit 4 s klip, ara render yok. Başlangıç 100 bin ses.
- **Sessiz patch'ler** (Furkan'ın kararı, 26 Aralık 2026; üretici: `synths/SynthV4/DataGen/`):
  - Üretici plugin'dekiyle aynı `draw(Character::dataGen, rng)` fonksiyonunu kullanır (`synths/SynthV4/Random/Characters.cpp`).
  - Seslilik kontrolü sabit bir notayla değil, kaydedilecek klibin kendisinde, gerçek nota ve nota süresiyle yapılır. Bu yüzden `Randomiser::make()` ve `loudness()` kullanılmaz: onlar sabit 57 notasını 0,6 sn, efektsiz ve attack'ı en çok 5 ms'ye indirerek dinler.
  - Klip sessizse patch, nota ve nota süresi birlikte yeniden çekilir. Yalnızca birini değiştirmek dağılımı kaydırır.
  - Kaç adayın elendiği üretim raporuna yazılır.
  - Eşik: klibin en gür 400 ms'sinin RMS'i −50 dBFS altındaysa sessizdir. Üreticinin tam tarifi: [12](12-V4-DataGen-Promptu.md).
- Kategorik cross-entropy, sürekli L1. Etkisiz parametre kayba girmez.
- A ve B yer değişince aynı ses çıkabilir. FM kapalıyken A her zaman daha gür olan olur.
- Değerlendirme plugin koşulunda: ses farkı, R², temel çizgiler.
- Eski `sequenced_*.py` ve model011/012 kullanılmayacak, yeni ve küçük bir `ml/` hattı yazılacak.
- Beklemedeki fikirler: motorla arama, hedefin gölgesi, kilitle ve yeniden ara, aday haritası, katman katman dinleme.
