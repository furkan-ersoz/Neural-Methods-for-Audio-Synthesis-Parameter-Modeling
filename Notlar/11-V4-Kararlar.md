# V4: verilen kararlar

25 Aralık 2026'da B2'den arayüzün sonuna kadar olan iş, Furkan'ın isteğiyle ara onay beklemeden yapıldı. O sırada verilen kararlar burada. "Furkan" yazmayan kararlar Claude'undur ve geri alınabilir.

## Tasarım (Furkan onayladı)
- 47 parametre ve 4 çalma kontrolü, 8 wavetable, sınıf yapısı.
- Unison sabit 7 kopya. Mod wheel sabit vibrato. FM, B'yi level'dan önce alır. Level hedefi bütün sesin seviyesi.

## B1. Osilatör
| Karar | Neden |
|---|---|
| Warp'lar bir periyoda uygulanıp frekans alanında bant sınırlanıyor | Aliasing yapısal olarak oluşmuyor, 2 kat örnekleme yetiyor |
| Sync'te seviye periyot boyunca düşüyor | Tam sayı oranlarda perde bir oktav yukarı kaçmasın |
| Fold'a sine karışıyor | Kare dalga katlanınca susmasın (V3'teki S4 hatası) |
| Warp ve FM gürlüğü telafi ediliyor | Knob tınıyı değiştirsin, sesi kısmasın |

## B2. Noise, mikser, filtre
| Karar | Neden |
|---|---|
| Noise renkleri gürlük standardına (BS.1770) göre eşit | "Gürlük" kulağa göre eşit olsun; düz RMS'te koyu noise kısık duyulur |
| Noise stereo, her notada farklı ama tekrarlanabilir | Aynı parti her render'da aynı sesi verir |
| Rezonans en fazla Q 12, kendi kendine ötmez | Çalarken güvenli |
| Rezonans knob'u başta hızlı açılıyor | Küçük değerler de duyulsun |
| Yüksek rezonansta geçiş bandı en çok 4,4 dB kısılıyor | Tepeye yer açılsın |
| Drive filtreden önce, gürlüğü telafi edilmiş yumuşak doyum | Karakter eklesin, seviye sıçratmasın |
| Filtre tipi değişimi yaklaşık 2 ms'de geçiyor | Tık olmasın |
