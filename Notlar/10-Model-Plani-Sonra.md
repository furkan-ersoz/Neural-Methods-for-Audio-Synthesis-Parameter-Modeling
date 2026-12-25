# Model planı (sonraki aşama)

Şu an kapsam dışı. Motor dondurulup arayüz bittikten sonra ele alınacak.

- İlk deneme: bütün parametreleri tek seferde tahmin eden tek model. Door ve frame modelleri yok.
- **Girdi: ham dalga formu.** Spektrograma çevirmeden, öğrenilen 1D CNN katmanlarıyla özellik çıkarılır, üstüne transformer gelir. MERT'in kendisi kullanılmayacak, yalnızca bu yaklaşım. 44,1 kHz'de kendi verimizle eğitilir.
- Karşılaştırma için aynı veriyle log-mel'li bir kontrol modeli.
- Veri: knob değerleri düzgün dağılımdan, notalar C1–C6, velocity değişken, sabit 4 s klip, ara render yok. Başlangıç 100 bin ses.
- Kategorik cross-entropy, sürekli L1. Etkisiz parametre kayba girmez.
- A ve B yer değişince aynı ses çıkabilir. FM kapalıyken A her zaman daha gür olan olur.
- Değerlendirme plugin koşulunda: ses farkı, R², temel çizgiler.
- Eski `sequenced_*.py` ve model011/012 kullanılmayacak, yeni ve küçük bir `ml/` hattı yazılacak.
- Beklemedeki fikirler: motorla arama, hedefin gölgesi, kilitle ve yeniden ara, aday haritası, katman katman dinleme.
