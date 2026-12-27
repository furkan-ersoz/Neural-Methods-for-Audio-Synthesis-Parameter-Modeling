# Smart Synthesizer (Neuroscillator): genel durum

Son güncelleme: 25 Aralık 2026. Projenin güncel notları artık bu klasörde. Vault'taki notlar arşivdir.

> **SynthV4 (26 Aralık 2026):** Yeni motor ve arayüz `v4-engine` dalında bitti, motor `v4-engine-1.0` olarak donduruldu. Eğitilen model `v4-plugin-model` dalında plugin'in içinde çalışıyor. Sırada Cubase denemesi var. Bu sayfanın kalanı V3 hattını anlatır. Ayrıntı: [08](08-V4-Motor-Plani.md), [11](11-V4-Kararlar.md).

## Tek paragrafta

Altyapı çalışıyor: motor, veri üretici, eğitim hattı, ONNX aktarımı ve plugin uçtan uca bağlı. Ama asıl işlev henüz çalışmıyor. Bir ses bıraktığında plugin'in bulduğu patch, hedefe rastgele bir patch'ten yalnızca biraz daha yakın. Bunun ana nedeni model mimarisi değil. Plugin'de bir FFT hatası, veri setinde yanlış dağılım ve motorda birbirinden ayırt edilemeyen parametreler var. Üçü de düzeltilebilir.

## Ölçülen durum

150 hedef ses, ortalama log-mel farkı (düşük = iyi):

| Durum | Fark |
|---|---|
| Aynı patch'i tekrar çalmak (ölçüm tabanı) | 0,8 dB |
| Modelden başlayıp motorla 400 deneme aramak (16 ses) | 3,5 dB |
| FFT hatası düzeltilmiş plugin | 9,9 dB |
| **Plugin'in bugünkü hali** | **11,4 dB** |
| Rastgele patch | 14,1 dB |

Bu sesler kendi synth'imizden geldi. Gerçek kayıtlarla henüz hiç ölçüm yapılmadı.

## En önemli beş bulgu

1. **Plugin modele yanlış ses gösteriyor.** `MelSpectrogram.cpp:118` FFT girdisini yanlış yerleştiriyor, her ses bir oktav aşağıda görünüyor. Tek satırlık düzeltmeyle C++ çıktısı Python ile aynı oluyor. → [03](03-AI-Modelleri.md)
2. **Raporlanan MSE'ler gerçek kullanımı göstermiyor.** Değerlendirmede modele ara render ("kopya kâğıdı") ve doğru önceki parametreler veriliyor. Plugin'de ikisi de yok. → [03](03-AI-Modelleri.md)
3. **OSC A ve OSC B seviyeleri aynı işi yapıyor.** İki osilatör önce toplanıyor, sonra seviye ve zarf uygulanıyor. (0,9 / 0,3) ile (0,3 / 0,9) birebir aynı sesi veriyor. Hiçbir model bunu ayıramaz. → [02](02-Synth-Engine-ve-MIDI.md)
4. **LFO verisi öğrenilebilir değil.** Aktif LFO'ların %76'sı 0,1 Hz'in altında ve sesler ortalama 0,7 saniye. Ayrıca LFO etiketleri yanlış slota bağlanıyor. → [03](03-AI-Modelleri.md)
5. **Akorlarda nota kayboluyor.** Uzun release'le üçüncü 4 sesli akorda 4 notadan yalnızca 1'i çalıyor. → [02](02-Synth-Engine-ve-MIDI.md)

## Dosyalar

| Dosya | İçerik |
|---|---|
| [01-Mimari.md](01-Mimari.md) | Sistem bugün gerçekte nasıl çalışıyor |
| [02-Synth-Engine-ve-MIDI.md](02-Synth-Engine-ve-MIDI.md) | Motor ve MIDI hataları, V4 motor önerisi |
| [03-AI-Modelleri.md](03-AI-Modelleri.md) | Model doğruluğu, sequenced learning kararı, parametre parametre plan |
| [04-GUI-ve-Kullanislilik.md](04-GUI-ve-Kullanislilik.md) | Arayüz hataları, konsept görsel, ürün değeri |
| [05-Versiyon-Altyapisi.md](05-Versiyon-Altyapisi.md) | Çok versiyonlu yapı devam etmeli mi |
| [06-Yol-Haritasi.md](06-Yol-Haritasi.md) | Fazlar ve bitiş ölçütleri |
| [07-Gecmis-ve-Duzeltmeler.md](07-Gecmis-ve-Duzeltmeler.md) | Deney geçmişi, vault'taki eskimiş bilgiler |
| [08-V4-Motor-Plani.md](08-V4-Motor-Plani.md) | V4 kararları, parametreler, fazlar ve testler |
| [09-V4-Code-Promptu.md](09-V4-Code-Promptu.md) | Claude Code için motor promptu |
| [10-Model-Plani-Sonra.md](10-Model-Plani-Sonra.md) | Model fikirleri, şu an kapsam dışı |
| [11-V4-Kararlar.md](11-V4-Kararlar.md) | V4 yapılırken verilen kararlar ve gerekçeleri |
| [12-V4-DataGen-Promptu.md](12-V4-DataGen-Promptu.md) | Claude Code için veri üretici promptu |
| `olcumler/` | Bu sayıları üreten testler ve ham sonuçlar |

## Kanıt düzeyi

Notlarda her bulgu şu etiketlerden birini taşıyor:
- **Ölçüldü**: gerçek motor veya plugin kodu derlenip çalıştırıldı.
- **Kodda görüldü**: kod okunarak bulundu, çalışırken denenmedi.
