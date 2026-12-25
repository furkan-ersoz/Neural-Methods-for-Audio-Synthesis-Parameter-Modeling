# Versiyon altyapısı

## Kısa cevap

Yarısını başarmışsın. **Ortak arayüz fikri doğru ve kalmalı. Her versiyon için klasör kopyalama bırakılmalı.**

## İşleyen kısım

- `ISynth` ve `SynthRegistry`: veri üretici motoru tanımadan çalıştırabiliyor. Bu değerlendirmede de gerçek motoru plugin olmadan çalıştırmamı sağladı.
- `PARAM_DESCRIPTORS`: parametreler plugin'e ve arayüze tek listeden gidiyor.
- `config.yaml`: Python tarafı modül listesini config'den okuyor.

## İşlemeyen kısım

| Sorun | Sonucu |
|---|---|
| Her versiyon bütün kodu kopyalıyor | FFT hatası dört kopyada birden var: şablon, V1, V2, V3 |
| "Python'a dokunmadan yeni versiyon" yalnızca aynı 12 modül için doğru | `DatasetWriter`, `ISynth` bayrakları ve `InferenceEngine` 12 modülü ve 4 LFO'yu elle yazılmış biliyor |
| Yeni parametre üç yerde elle eşleniyor | `toVector` / `fromVector` sırası kayarsa hata sessiz kalır |
| `SynthVersionAdder.py`, eski versiyondan kopyalarken plugin kodunu değiştirmiyor | V2 ve V3'ün kodu aynı: `SV02`. Host ikisini karıştırabilir |
| Etiketler elle tekrarlanıyor | Exp016 config'i hâlâ "fm, rm" yazıyor, motorda "mirror, ring" var |

## Neden tam genel bir arayüz kurmayalım

Tek geliştirici, tek ürün var. V1 ve V2 kullanılmıyor. Her versiyonla uyumlu bir katman, her değişiklikte bakım ister ama kullanıcıya bir şey katmaz. Eski sürümleri git etiketi zaten saklar.

## Önerilen yapı

```
SS/
  engine/       tek motor (ISynth'i uygular)
  schema/       synth.json: parametre, aralık, birim, eğri, modül, etiketler, tahmin edilir mi
  plugin/
  datagen/
  ml/
  tests/
  Notlar/
```

- `synth.json` tek kaynak. C++ tablosu ve Python config'i ondan üretilir, elle eşleme kalmaz.
- Şemanın bir sürüm numarası olur. Veri seti, model ve preset bu numarayı taşır, uyuşmayan model yüklenmez.
- Eski preset için küçük bir dönüştürücü yeterli.
- V1, V2 ve şablon `arsiv-v3` git etiketinden sonra ana daldan çıkar.

Yeni bir versiyon böylece yeni klasör değil, şema sürümü ve git dalı olur.
