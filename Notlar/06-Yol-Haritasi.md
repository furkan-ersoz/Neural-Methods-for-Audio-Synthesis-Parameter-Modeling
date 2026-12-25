# Yol haritası

> **Güncelleme, 25 Aralık 2026:** Geçerli sıra motor → testler → arayüz → model. Ayrıntı [08-V4-Motor-Plani.md](08-V4-Motor-Plani.md). Aşağıdaki fazlar eski plandır, yalnızca Faz 0'daki repo işleri ve Faz 5 hâlâ geçerli.

Sıra bilinçli: motor değişirse veri ve model geçersiz olur. Önce motor, sonra veri, sonra model.

## Faz 0: zemini sağlamlaştır
- [ ] Haziran'dan beri commit edilmemiş 10 dosyayı commit et, `arsiv-v3` etiketi koy
- [ ] Repoyu exFAT diskten APFS'ye al. exFAT'taki `._` dosyaları `.git` içine de girmiş, git hata veriyor. `.git` 11 GB, 4,3 GB'ı çöp
- [ ] Exp017'nin `.pt` ağırlıkları bu diskte yok, yalnızca ONNX var. RunPod'da duruyorsa indir
- [ ] FFT düzeltmesi (tek satır)
- [ ] Model dosyalarını plugin paketinin içine koy
- [ ] `CLAUDE.md` eski vault yolunu gösteriyor, `Notlar/` olarak değiştir

**Bitti sayılır:** plugin Cubase'de açılıyor, model yükleniyor, C++ ve Python mel çıktısı testle eşit.

## Faz 1: V4 motor ve MIDI
- [ ] Ses atamayı yeniden yaz (M1–M7)
- [ ] Yeni sinyal yolu, global reverb/delay (S1, S5, S8, S10–S12)
- [ ] PolyBLEP, hard sync, fold, filtre, release (S2–S4, S6, S7, S9)
- [ ] Velocity, sustain, pitch bend, mod wheel, All Notes Off
- [ ] `synth.json` ve tek motor klasörü
- [ ] Parametreleri azalt

**Bitti sayılır:** 02'deki her madde için geçen bir test var. 10 dakika MIDI çalmada takılı veya kayıp nota yok. Sonra motor dondurulur.

## Faz 2: ölçüm ve arama
- [ ] Değerlendirme aracı: ses farkı, R², temel çizgiler
- [ ] 100 seslik sabit gerçek ses seti
- [ ] Plugin içinde motorla arama, arka planda, iptal edilebilir
- [ ] Perde tespiti ve kırpma

**Bitti sayılır:** kendi synth'imizin seslerinde ortalama fark 4 dB altında, ses başına 15 s içinde.
Bu faz sonunda, yeni model olmadan da kullanılabilir bir sürüm çıkar.

## Faz 3: yeni veri ve tek model
- [ ] Örnekleme, nota, klip uzunluğu ve LFO düzeltmeleri
- [ ] 100 bin örnek, tek model, cross-entropy + maskeli kayıp
- [ ] Bugünkü zincirle aynı koşulda karşılaştır
- [ ] Gerekirse 1 milyon örnek, ardından flow matching

**Bitti sayılır:** aramasız tahmin 6 dB altında, tahmin edilen parametrelerin yarısında R² > 0,5. Bu iki sayı ilk hedef tahminidir, ilk deneyden sonra güncellenir.

Exp017'nin 12 modül eğitimi toplam 1 saat 44 dakika GPU süresi almış (door hariç). Denemek pahalı değil.

## Faz 4: arayüz
- [ ] Eşleştir / Düzenle / Makro ekranları
- [ ] Birimler, canlı ekranlar, A-B, adaylar, kilit

G1 ve G2 küçük düzeltmeler, Faz 1'de test ederken gerekecek.

## Faz 5: gerçek dünya ve yayın
- [ ] Stem ayırma
- [ ] AU formatı, imzalama, ONNX Runtime'ı pakete gömme (şu an Homebrew yoluna bağlı)
- [ ] Beta testçiler, demo videosu

## Karar bekleyenler
1. **ENV2'nin rolü:** önerim filtre/mod zarfı. Diğer seçenek OSC B'nin kendi amp zarfı.
2. **LFO sayısı:** önerim 4 yerine 2.
3. **Arama süresi:** kullanıcı 10–15 s bekler mi? Önerim evet, ilk tahmin anında gelir, sonra iyileşir.
