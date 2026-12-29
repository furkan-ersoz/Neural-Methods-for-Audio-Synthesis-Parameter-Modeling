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

## B3. Zarflar, LFO, modülasyon
| Karar | Neden |
|---|---|
| Attack 0'dan tama, decay ve release 60 dB inene kadar geçen süre | Süreler ölçülebilir ve modelin öğrenebileceği kadar net |
| Zarf köşeleri 0,2 ms yuvarlanıyor, release −110 dB'de bitiyor | Kısa release'te bile tık yok |
| LFO saw aşağı iniyor (1'den −1'e) | Ritmik vuruş gibi duyulur; yukarı çıkan yön ENV2 ile yapılabilir |
| Sample & hold dizisi her notada aynı | Aynı patch hep aynı sesi verir |
| Seviye modülasyonu yalnızca kısar | Patch seviyesi hiçbir zaman aşılmaz |
| Knob hareketleri 8 ms'de yumuşatılıyor, zarf süreleri ve seçimler hemen değişiyor | Zipper sesi yok |

## B4. Voice, MIDI, Standalone
| Karar | Neden |
|---|---|
| Aynı anda 16 nota, arkada 32 yuva | Çalınan voice kendi yuvasında 4 ms söner, yeni nota beklemeden başlar |
| Çalma sırası: en kısık bırakılmış, pedalla tutulan en eski, tuşu basılı en eski | Kulağın en az fark edeceği nota gider |
| Aynı notaya tekrar basınca eskisi normal release'e girer | Doğal duyulur, pedal altında birikme olmaz |
| Motor 16 örneklik sabit adımlarla çalışır | Sonuç host'un blok boyutundan bağımsız, birebir aynı |
| Toplam gecikme 64 örnek (44,1 kHz'de 1,5 ms), host'a bildiriliyor | Cubase telafi eder |
| Bütün MIDI kanalları dinlenir, aftertouch yok sayılır | Aftertouch'ın patch'te karşılığı yok |
| CC120 4 ms'de susturur, CC123 pedal dahil her şeyi bırakır | "Panic" her zaman çalışsın |
| Voice toplamı 0,5 ile çarpılır; tam velocity'de tek nota −18 dBFS RMS | Akorlara yer kalsın |
| Standalone yeni bir klavyeyi ilk gördüğünde kendisi açar | JUCE'nin hazır uygulaması bunu yapmıyor |
| Sanal MIDI portları (IAC, DAW çıkışları) kendiliğinden açılmaz | Aynı nota iki kez gelmesin |

Standalone'un sessiz olmasının nedeni: denediğin sürümde motor henüz boştu. Q49 ayarlarda zaten açıktı.

## B5. Efektler, limiter, ekran verisi
| Karar | Neden |
|---|---|
| Mix %50'ye kadar kuru sesi azaltmaz, %50'den sonra azaltır | Efekt açınca nota geri çekilmesin; %100 tamamen ıslak |
| Delay süresi değişince eski ve yeni yankı 30 ms'de geçişir | Perde kayması ve tık yok |
| Her yankı tekrarı biraz yumuşar (9 kHz üstü, 40 Hz altı) | Birikme ve çamur olmasın |
| Reverb 8 hatlı geri besleme ağı, kaybı hattın boyundan hesaplanıyor | Knob'daki saniye gerçek RT60 olsun (0,2–10 s arasında ölçüldü) |
| Decay uzadıkça reverb seviyesi biraz telafi ediliyor | Knob uzunluğu değiştirsin, gürlüğü az |
| Limiter 1 ms ileri bakar, tavan −0,3 dBFS, altında ses bit bit aynı | Hiçbir patch kırpılmaz, normal seviyede renk katmaz |
| Master volume limiter'dan önce | Tavan her zaman geçerli |
| Ekran verisi kilitsiz üçlü tampondan, saniyede 60 kez | Arayüz sesi hiç bekletmez; ekran açıkken ses birebir aynı kalır |

## C. Preset'ler ve dondurma
| Karar | Neden |
|---|---|
| 30 preset `presets/factory.json` içinde, yalnızca varsayılandan farklı değerler yazılı | Elle düzenlenebilir; hatalı değer derlemeyi durdurur |
| Preset'ler gürlükçe eşitlendi (−23,5 ile −16,5 LUFS arası), 4 sesli akorda limiter'a girmez | Preset gezerken seviye sıçramasın |
| Hiçbir parametre çıkarılmadı | Ölçümde 47'si de duyuluyor, aynı işi yapan çift yok ([ölçüm](olcumler/sonuc_v4_duyulurluk.md)) |
| 8 tablo aynen kaldı | Dinleyerek seçmek senin işin |
| Motor önce `rc1` olarak etiketlendi | Plan "sen sesten memnunsun" şartını koyuyor |
| **Motor 26 Aralık 2026'da `v4-engine-1.0` olarak donduruldu** | Furkan dinleyip onayladı. Ses rc1 ile aynı; model bu sürümle eğitilir |
| Preset'lerin sesi bir referans dosyasıyla sabitlendi | Arayüz işi sırasında ses değişirse test yakalar |

Preset'ler ölçümle ve ses bilgisiyle ayarlandı, tınıyı Furkan dinleyip onayladı.

## D. Arayüz
| Karar | Neden |
|---|---|
| Modüller sinyal sırasıyla: Osc A, Osc B, Noise → Filter ↓ ENV 1 → Delay → Reverb → Output | Akış ekrandan okunur, kablo gerekmez |
| Kehribar yalnızca ses akışı, mavi yalnızca model akışı | İki akış karışmasın |
| Kehribar hatların parlaklığı motorun o noktadaki gerçek seviyesi | Kapalı kaynak karanlık kalır |
| Mavi akış yalnızca model çalışırken ve bulunan değerler knob'lara giderken hareket eder; model yoksa panel nedenini yazar | Çalışıyormuş gibi göstermek yanıltıcı olurdu. Durum `Plugin/NeuralFlow.h` içinde, ayrıntı H bölümünde |
| Modülasyon, hedef knob üzerinde hareketli beyaz noktayla görünüyor | Kablo yerine motorun gerçek değeri |
| Etkisi olmayan modülün ekranı soluk (Amount 0, seviye Off) | Neyin duyulduğu bir bakışta belli olsun |
| Nota çalmıyorken ekranları yine motorun kendi kodu çiziyor | Ekran ile ses ayrışmasın |
| Pencere 1240×760, oranı sabit, %75 ile %200 arası ölçeklenir, boyut kaydedilir | Her boyutta sığar, hiçbir yazı kesilmez |
| Değere tıklayınca yazılabiliyor, çift tık varsayılana döner, sağ tık host menüsünü açar | Alışılmış plugin davranışı |
| Bilgisayar klavyesi yalnızca Standalone'da nota çalar | Cubase'in kısayollarını çalmasın |
| Preset yüklemek volume, tune, bend ve velocity'yi değiştirmez | Bunlar çalma kontrolü, patch değil |
| Kendi preset'lerin `~/Library/Audio/Presets/SmartSynth/SynthV4` içinde | macOS'un alışılmış yeri |
| Hedef ses paneli dosyayı okuyor, dalgayı, log-mel resmini ve notayı gösteriyor | Bunlar modelsiz de gerçek; eşleştirme H bölümünde |
| Yapılmadı: hedefin gölgesi, kilitle ve yeniden ara, aday haritası, katman katman dinleme | 08'de beklemede |

## E. Random modülü (26 Aralık 2026)
| Karar | Neden |
|---|---|
| Beş karakter: Random, DataGen, Bass, Lead, Pad | Üst sınır 5; Random ve DataGen istenmişti, kalan üçü birbirinden en uzak temel türler |
| Her parametrenin kendi aralığı ve dağılımı var: knob boyunca düz, birimde doğrusal, logaritmik, çan | Cutoff ve süreler logaritmik, seviye ve yüzdeler doğrusal, detune ve resonance çan |
| Bas, lead ve pad'de modüller olasılıkla açılır (ör. Pad'de reverb %95) | Her patch'te her şey açık olursa hepsi birbirine benzer |
| Random gerçekten her knob'da düz dağılım; yalnızca hiç duyulmayan patch yeniden çekilir | "Direkt tüm parametreler random" |
| Bass, Lead ve Pad factory preset'lerin yüksekliğine getirilir (-20 LUFS) | Tuşa her basışta ses seviyesi zıplamasın. Volume knob'una dokunulmaz |
| Random ve DataGen'in seviyesi düzeltilmez | Dağılımları bozulmasın |
| **DataGen geçici**: 03 ve 10'daki V4 veri kurallarıyla yazıldı | V4 veri üreticisi henüz yok; ayrıca konuşulacak. Modül açılma olasılıkları (B %50, noise %30, LFO %50, delay/reverb %30) benim tahminim |
| DataGen'de tek LFO hep LFO 1, ikisi açıksa yavaş olan LFO 1; FM yokken A daha gür | Aynı sesin iki farklı etiketi olmasın |
| DataGen'de amp attack en çok 3000 ms (knob'un tamamı 10 sn), dağılım knob üzerinde düz | Furkan'ın kararı. 4 sn'lik klipte daha yavaşı neredeyse duyulmaz |
| Sıra: arka planda çek, dinle, yalnızca kabul edilene kay. 20 adayın hepsi sessizse eski patch kalır | Reddedilen patch'in hiçbir değeri knob'lara veya motora ulaşmaz. Önceden 20. aday sessiz de olsa döndürülüyordu |
| V3'ün Random kodu ve profilleri kullanılmadı | V3'te kategorikler 6 basamakla sınırlıydı (G5) ve log iki kez uygulanıyordu (K3) |
| Tanımlar tek dosyada, JUCE'siz: `Random/Characters.cpp` | Veri üretici de aynı kodu kullanacak |
| Mavi hat artık "Knob values" (model, Random ve preset); üretilen değerler oradan akar, yaklaşık 1,3 saniyede söner | Senin önerin. Modelin durumunu değiştirmez |
| Preset'ler de aynı şekilde kayar; mavi sinyal preset kutusundan çıkar. Kayma tek yerde: `Plugin/PatchGlide.cpp` | Furkan'ın isteği. Kod tek olunca Random ile preset aynı davranır |
| Pencere kapalıyken preset hemen değişir; hızlı art arda tıklamada son preset geçerli | İzleyen yokken beklemenin anlamı yok |
| Kablolarda ok yok, modüle girdiği ve çıktığı yerde küçük jak kutusu var; sinyal gelince jak yanar | Furkan'ın isteği |
| Patch arka planda çekilip dinlenir | Arayüz thread'indeyken pencere 42–84 ms donuyordu |
| Sinyal basınca hemen yola çıkar (4500 piksel/sn), ulaştığı modülün knob'ları 0,55 sn'de yerine kayar; toplam yaklaşık 1 sn | Furkan'ın isteği: hareket görülsün ama uzun sürmesin |
| Kayan, gerçek parametrelerdir; çalan ses de onlarla birlikte geçer | Ekran ile ses aynı kalır. Önceki "ses hemen değişir" kararının yerine geçti |
| Tablo, filtre tipi gibi menüler kaymaz, sinyal gelince değişir | Arada anlamlı bir değerleri yok |
| Kayma sırasında preset yüklemek, knob tutmak veya otomasyon kazanır; proje kaydedilirse bitmiş patch yazılır | Yarım patch kaydedilmesin, kullanıcıyla çekişmesin |
| Noise ekranı filtre tablosunu yalnızca örnekleme hızı değişince kurar; akış katmanı yalnızca kablo şeritlerini yeniler | Her karede milisaniyeler alıyordu, knob elle çevrilince de |
| Random; volume, tune, bend ve velocity'ye dokunmaz | Preset'lerle aynı kural |
| Seçilen karakter projeyle kaydedilir | Proje açılınca kaldığın yerden devam |

## F. Veri üretici (26 Aralık 2026)
Kod `synths/SynthV4/DataGen/` altında. Klibin tarifi [12](12-V4-DataGen-Promptu.md) dosyasında, aşağıdakiler yaparken verilen kararlar.

| Karar | Neden |
|---|---|
| `SynthEngine::reset()` isteğe bağlı bir nota seed'i alıyor, üretici bunu klibin seed'inden türetip etikete yazıyor | Yoksa her klipte birebir aynı noise dizisi çalardı ve ham dalgayla eğitilen model onu ezberleyebilirdi. Furkan onayladı |
| **Motor hatası düzeltildi:** OSC B iki periyot arasında geçerken FM biterse B yarım geçişte kalıyor ve position modülasyonunu izlemiyordu. Üç yerde çıkıyordu: `reset()` sonrası, art arda notalarda ve nota basılıyken FM'den çıkınca | Furkan'ın kararı. Tek satır, `Oscillator::control()` içinde; her hali ayrı test koruyor. Taze motorda ses `v4-engine-1.0` ile bit bit aynı (690 render), deneme seti değişmedi. Etiket yerinde duruyor, yani bu düzeltme `v4-engine-1.0` içinde yok |
| Eleme nedeni ölçülüyor: aday sırayla hızlı attack, filtre kapalı, seviye modülasyonu kapalı halde yeniden çalınır; sesi duyuran ilk değişiklik nedendir | Tahmin yerine deney. Elenen aday başına en çok 3 ek render |
| Elenen adaylar da `rejects-*.bin` içinde | Elemenin dağılımı nasıl kaydırdığı sonradan incelenebilsin |
| 16 bite çevirirken dither yok | Sonuç tekrarlanabilir kalsın; sinyal zaten -1 dBFS'e yükseltiliyor |
| Üretici de plugin gibi denormal sayıları sıfırlıyor | Aynı ses; x86'da ayrıca hız |
| Manifest'teki her şey (git commit'i dahil) aynı değilse devam etmiyor | İki farklı motorun sesi tek sette karışmasın |
| Parça `.tmp` adıyla yazılır, bitince adı değişir, etiket en son | Yarım parça hiçbir zaman geçerli görünmez |
| Aynı klasöre iki üretim birden yazamaz | Birbirinin dosyasını bozmasınlar |
| A'nın temel frekansı (nota + Coarse + Fine) 30 Hz altındaysa DataGen adayı çalınmadan elenir; patch, nota ve süre birlikte yeniden çekilir | Furkan'ın kararı. Modelin mel'i de 30 Hz'ten başlıyor. Diğer karakterlerde ve plugin'in Random düğmesinde sınır yok, manifest'te `lowest_hz` onlarda `null` |
| Nedeni `too_low`, listenin sonuna eklendi; seviyesi NaN | Eski setlerin neden kodları değişmez ve okunmaya devam eder. Aday hiç çalınmadığı için seviyesi yok |
| Motor ve Random, Debug derlemede de `-O2` | `-O0` ile 10 ses gerçek zamana yetişmiyordu. M2'de 1 saniyelik 10 ses en ağır preset'te 584 ms'den 93 ms'ye indi, dondurulmuş ses testi Debug'da da geçiyor |
| `Ui.tripleBufferNeverTears` içinde yazan, her 1000 blokta okuyanı bekler | Okuma sayısı artık işlemci yüküne bağlı değil. Aynı anda 40 kopyası geçti, bilerek bozulan tampon 3 denemede 3 kez yakalandı |
| Motor testlerindeki bellek sayacı Linux'ta `malloc` ailesini kendisi tanımlıyor | glibc'de macOS'taki gibi bir dinleme noktası yok |

**Deneme seti** (1000 klip, seed 1): 1208 adayın 119'u (%9,9) 30 Hz altında kaldığı, 89'u (%7,4) sessiz olduğu için elendi. Sessizlerin 80'i filtreden, 4'ü yavaş attack'tan, 5'i diğer. M2'de saniyede mono 118 klip.

30 Hz sınırından önce aynı seed'de 1090 adayın 90'ı (%8,3) elenmişti, hepsi sessizdi; kliplerin 95'i 30 Hz altındaydı. Hiç pes aday çekilmeyen 898 klip iki sette bit bit aynı. Sınırın yan etkisi: nota ve A Coarse artık tam eşit dağılmıyor. 24-35 arası notalar kliplerin %19,0'ından %12,7'sine, -12'nin altındaki Coarse %24,6'dan %19,5'e indi.

**Model aşaması için not:** Kliplerin %11'inde A FM kullanıyor ama B kapalı. O kliplerde B duyulmaz ama varsayılan ayarlarıyla A'nın tınısını belirler. Kayıptan çıkarılacak etkisiz parametreler seçilirken bu istisna unutulmamalı.

## G. Eğitim hattı (26 Aralık 2026)
Kod `ml/` altında, kullanımı [ml/README.md](../ml/README.md) içinde, istenen iş [13](13-V4-Egitim-Promptu.md) dosyasında.

| Karar | Neden |
|---|---|
| DataGen'in çalma ve int16 yazma kodu `ClipMaker::render()` oldu, `synths/SynthV4/Render/` onu çağırıyor | Ölçüm ile veri aynı yoldan ses üretsin. DataGen çıktısı önceki setlerle bit bit aynı kaldı (300 mono, 300 stereo klip). Furkan onayladı |
| Etkisizlik kurallarına üç durum eklendi: nota attack bitmeden bırakılırsa decay ve sustain, nota 60'ta keytrack, B kapalı ve A FM iken B'nin unison'ı | Motor kodunda bu durumlarda sesi hiç değiştirmiyorlar. Attack kuralı kliplerin %11'inde ENV1'i, açık ENV2'lerin %24'ünü ilgilendiriyor. Furkan onayladı |
| İki model de aynı 203 boyutlu durumu üretir (parametreler, nota süresi, açık/kapalı), çözen kod tek | Regresyon, flow, ölçüm ve ONNX aynı çeviriyi kullanır |
| Kapalı modülün seviyesi regresyonda kayba girmez | Bilgiyi açık/kapalı çıktısı taşır |
| Flow'da seçimler ve açık/kapalı -1/+1 olarak akar, kayıp önce parametre içinde sonra parametreler arasında ortalanır | 49 sınıflı Coarse tek bir knob kadar ağırlık alır |
| Regresyonda cross-entropy sınıf sayısının logaritmasına bölünür | Her seçim aynı yerden başlar |
| Mel tabanı -60 dB, bant başına ortalama ve standart sapma | 16 bit yuvarlama gürültüsü tabanın altında kalır |
| Hazır mel her zaman `<set>-mel` klasöründe | Eğitim ve ölçüm ayrıca yer sormaz |
| Stereo set mono okununca karışım yeniden -1 dBFS'e getirilir | Model her zaman aynı tepeyi görür, plugin de öyle yapacak |
| Her adımın verisi ve gürültüsü seed ile adım numarasından türetilir | `--resume` rastgelelik durumu saklamadan birebir sürer |
| Tahminler hedefin nota seed'iyle değil başka bir seed'le çalınır | Plugin hedefin noise dizisini bilemez |
| 16 adaydan seçim log-mel farkına göre, yalnızca hedef sesle | Etikete bakmak kopya olurdu |
| Ölçüm önce test etiketlerini aynı seed'le yeniden çalar, 1 dB'den fazla fark varsa durur | Set ile motor sürümünün aynı olduğu kanıtlanır |
| ONNX opset 18, testler ONNX Runtime 1.26.0 ile | V1-V3 sürüm sabitlemiyor, Homebrew'daki kütüphaneye bağlanıyor; Mac'te kurulu olan 1.26.0 |
| MPS'e `non_blocking` kopya yok | Eğitim koşulunda 300 grubun 298'i GPU'ya bozuk ulaşıyordu; kaybın eksi çıkmasıyla fark edildi. Test koruyor |
| `/etc/rp_environment` varsa `ml/runpod.sh` başında yüklenir, komut satırında verilen değişken dosyadakini ezer | Etkileşimsiz SSH kabuğu RunPod değişkenlerini görmeyebilir; dosya pod'un bütün değişkenlerini içerdiği için `CLIPS` gibi bir ayarı sessizce değiştirebilirdi |
| `RUNPOD_CPU_COUNT` yoksa cgroup sınırı (v2 veya v1) yukarı yuvarlanır, sınır yoksa `nproc`; sonuç aynı adla dışa aktarılır | `nproc` bütün sunucuyu sayabilir. DataGen/runpod.sh ve ml/render.py zaten bu değişkeni okuyor |
| `END_POD=stop\|delete`, varsayılan boş. `delete` yalnızca `RUNPOD_VOLUME_ID` doluysa, en baştan kontrol edilir | RunPod belgesine göre pod silinince network volume dışındaki her şey silinir; `/workspace` normal volume disk ise eski kontroller sonuçları koruyamazdı |
| Veri klasörü `SETS` ile değişir | Setler pod'un hızlı yerel diskine alınabilsin, sonuçlar `WORK` altında kalsın |

**Bilinen sınır:** Kliplerin %35'inde A yalnız çalıyor ve klip -1 dBFS'e getirildiği için A Level sesten neredeyse okunamaz. Rapor bu klipleri ayrı satırda gösterir; düşük R² orada model hatası değildir.

**Ezber testi** (64 klip, M2, gerçek motorda çalınarak, log-mel farkı). Yalnızca hattın çalıştığını gösterir, modelin yeni seslerdeki başarısını değil:

| | Fark |
|---|---|
| Doğru etiket, başka nota seed'i | 0,24 dB |
| Regresyon (600 adım) | 0,72 dB |
| Flow, 16 adaydan en yakını (1200 adım) | 2,84 dB |
| Flow, 1 aday | 3,67 dB |
| Ortalama patch | 19,69 dB |
| Rastgele patch | 22,94 dB |

**ONNX** (M2 CPU): regresyon 30,7 MB ve 0,03 s. Flow 59,9 MB (kodlayıcı 30,1, adım 29,5, çözücü 0,2); 16 aday ve 32 adım 1,9 s, motorda çalmak 0,2 s. PyTorch ile en büyük parametre farkı, aralığın yüz binde 7'si.

**Doğrulanmadı:** CUDA (bf16, `torch.compile`), `ml/runpod.sh` gerçek bir pod'da, pod'u durdurma ve silme, gerçek `/etc/rp_environment` ve gerçek cgroup sınırı, bu değişikliklerin Linux'ta derlenmesi. Script'in adımları Mac'te sahte GPU komutuyla ve küçük modelle çalıştırıldı; ortam, çekirdek ve kapatma kuralları sahte dosyalar ve sahte `runpodctl` ile denendi.

## H. Model plugin'de (27 Aralık 2026)
İstenen iş [15](15-V4-Plugin-Model-Promptu.md) dosyasında. Kod `Plugin/Model/` altında, kullanımı [ml/README.md](../ml/README.md) içinde. Model: `flow-300000`, 16 aday.

| Karar | Neden |
|---|---|
| Plugin biçimi yalnızca VST3; Standalone denemek için duruyor | Furkan'ın kararı. AU çıkarıldı |
| V4'ün bütün yerel dosyaları `synths/SynthV4/local/` altında, yalnızca Python ortamı `~/ss-v4-ml/venv` içinde | Tek klasör. T7 exFAT, sembolik bağ tutmuyor |
| DataGen repo içine yalnızca git'in yok saydığı yere yazar | Setler yanlışlıkla commit'e girmesin |
| Model dosyaları derlemede pakete kopyalanır, kaynak `SSV4_MODEL_DIR`. Model yoksa plugin yine derlenir ve çalışır | Model değiştirmek kod değiştirmeden olsun |
| Her şey `model.json`'dan okunur; parametre şeması uymazsa model yüklenmez, neden panelde yazar | Yanlış model sessizce saçma patch vermesin |
| Uzaklık da ONNX: `distance.onnx`. `metrics.py` ile farkı en çok 1,5e-4 dB | Mel hesabını C++'ta ikinci kez yazmak V3'teki hatanın (03) kaynağıydı |
| ONNX oturumları bir kez açılır, aynı süreçteki plugin'ler paylaşır | Her kopya ayrı bellek harcamasın |
| Arama tek arka plan thread'inde, çekirdeklerin yarısıyla | Çalan ses etkilenmesin |
| Bulunan nota 24–84 dışındaysa oktav kaydırılır, nota bulunamazsa 60 | Model yalnızca bu aralığı gördü. Furkan onayladı |
| Güven: 16 adayın seçilenle aynı fikirde olma oranı (menüde aynı seçim, knob'da ±0,1) | Furkan onayladı |
| Yeni ses, preset, Random, proje açma veya pencereyi kapatma aramayı iptal eder | Kullanıcının son hareketi geçerli. Furkan onayladı |
| Yalnızca seçilen patch knob'lara ulaşır, `PatchGlide` ile | Adayların hiçbiri duyulmaz |
| Testlerdeki bellek sayacı artık thread'e özel değişken kullanmıyor | macOS'ta yeni bir thread'de ilk erişim bellek ayırıyor ve sayaç kendini çağırıp çöküyordu |

**C++ ile Python** (`deneme-100`, aynı ses, nota ve gürültü): 100 klibin hepsinde aynı aday seçildi. Parametre farkı aralığın yüz binde birinden, uzaklık farkı 0,09 dB'den küçük. Başı kesilen 3 klipte Python'a da kesilmiş ses verildi.

| `deneme-100`, seçilen adayın uzaklığı | Ortalama |
|---|---|
| Python, etiketteki nota | 4,83 dB |
| Plugin, etiketteki nota | 4,82 dB (ortanca 4,26, standart hata 0,33) |
| Plugin, notayı kendisi bulunca | 5,26 dB (ortanca 4,60, standart hata 0,38) |
| 300 bin raporu, 1000 klip | 4,75 dB |

Üçüncü satır plugin'deki gerçek kullanım; etiketteki notaya göre 0,44 dB daha kötü. 45 klipte nota bulunamadı ve 60 kullanıldı. Bulunan 55 notanın 43'ü osilatör A'nın perdesiyle uyuşuyor (oktav farkı sayılmadan, ±1 yarım ton); etiketteki notayla uyuşması beklenmez, Coarse sesi kaydırıyor.

**Süre** (M2, 100 aramanın ortancası, başka ölçüm çalışmazken): encoder 0,03 s, adımlar 2,09 s, 16 adayı çalmak 0,13 s, uzaklık 0,30 s; toplam 2,6 s, aramaların %95'i 3,3 s'nin altında. Oturumların ilk açılışı bir kez 1,7 s. **Bellek:** oturumlar açılınca 107 MB, aramalardan sonra 292 MB, en yüksek 466 MB (tek başına çalışan arama programı).

**Baştaki sessizlik:** ses, tepesine göre −80 dB'nin altında en az 5 ms sürerek başlıyorsa o baş kesilir. Furkan onayladı.

İlk kural −80 dB altında 100 ms veya −60 dB altında 200 ms istiyordu ve iki sorunu çıktı:

1. Kısa sessizlik kalıyor ve sonucu bozuyordu (`ml/leading_silence.py`, 20 klip, uzaklık sessizlik eklenmemiş asıl klibe göre):

| Eklenen | Attack hatası (knob, 0–1) | Uzaklık, ilk kural | Yeni kural |
|---|---|---|---|
| 0 ms | 0,024 | 4,51 dB | 4,51 dB |
| 10 ms | 0,119 | 4,95 dB | 4,48 dB |
| 30 ms | 0,071 | 5,64 dB | 4,48 dB |
| 80 ms | 0,095 | 6,44 dB | 4,48 dB |

   Attack hatası sütunu ilk kuralın; yeni kuralda üç süre için de 0,026. Yeni kural 30 ms ile ölçüldü. 10 ve 80 ms'de modele giden sesin bit bit aynı olduğunu `Target.silenceInFrontChangesNothing` testi gösteriyor.

2. −60 dB kolu gerçek yavaş açılışı da kesiyordu. Klip 45, 256 ms boyunca −60 dB altında:

| Klip 45, asıl klibe göre | Kesilen | Uzaklık | env1_attack (etiket 2137 ms) |
|---|---|---|---|
| İlk kural | 256 ms | 12,13 dB | 111 ms |
| Hiç kesilmeden (Python) | 0 | 8,30 dB | |
| Yeni kural | 13,7 ms | 7,53 dB | 3669 ms |

- `deneme-100`'de 3 klip kesiliyor (5,8, 13,7 ve 10,4 ms). Öteki 97 klibin sonucu ilk kuralla birebir aynı.
- Bedeli: 1100 eğitim klibinin 15'i (%1,4) kendiliğinden bu kadar yavaş açılıyor. Klip 45 dışındaki 14'ünde uzaklık ortalama 0,26 dB artıyor, en kötüsünde 2,0 dB.
- Sınırı: yalnızca gerçekten sessiz başlangıcı düzeltir. Gürültü tabanı −80 dB'nin üstünde olan kayıtlarda baş yine kalır, ölçülmedi.

**Doğrulanmadı:** Cubase'de açılış ve arama. Standalone'da elle ses bırakma: uygulama açıldı ve çalışır kaldı, ama ekran izni olmadığı için arama orada denenmedi; aynı arayüz test programında gerçek modelle denendi. Gerçek kayıtlarla ölçüm yapılmadı. Yeni CMake ayarları Linux'ta denenmedi. Plugin Homebrew'daki ONNX Runtime'a bağlı, başka bir Mac'te aynı kurulum olmadan açılmaz.

## I. Yayın (29 Aralık 2026)
Ayrıntı ve ölçümler [17](17-V4-Yayin-Gunlugu.md) içinde.

| Karar | Neden |
|---|---|
| AU geri geldi (yalnızca macOS) | Furkan'ın yayın isteği: Logic ve diğer AU programları VST3 açmıyor. `auval` geçiyor |
| Model repoda, `synths/SynthV4/model` içinde (60 MB, 4 ONNX dosyası) | Repoyu indiren herkes ve CI derleyebilsin |
| ONNX Runtime 1.26.0 resmi paketten iniyor, SHA-256'sı sabit; Homebrew'a bağ yok | Başka bir Mac'te Homebrew yok, plugin orada açılmazdı |
| Plugin ONNX Runtime'a bağlanmıyor, kendi kopyasını tam yoldan açıyor | DAW'da başka bir plugin'in farklı sürümüyle karışmasın |
| Her paket (VST3, AU, Standalone) kendi modelini ve kütüphanesini taşıyor | Kullanıcı yalnızca bir tanesini kopyalayabilir. Bedeli boyut: Mac paketi yaklaşık 200 MB |
| Intel Mac paketi yok | ONNX Runtime 1.24'ten beri Intel Mac için yayınlanmıyor |
| Windows'ta test programlarının yığını 8 MB | Testler bütün plugin'i yığına koyuyor, Windows'un 1 MB'ı yetmiyordu. Plugin'in kendisi yığında durmaz |
| Windows'ta bellek sayacı yalnızca `new`/`delete` görür | Orada `malloc` için macOS ve glibc'deki gibi bir dinleme noktası yok. Tam sayım Mac ve Linux'ta yapılıyor |
| Motor WebAssembly'ye de derleniyor (`Web/`) | Sitede kurulum olmadan çalınabilsin. 50 patch'te yerel motorla ortanca fark sesin 110 dB altında, en kötüsü 27 dB altında |

## Doğrulanmayanlar
- Linux ve Windows derlemesi CI'da testlerden geçiyor (bölüm I), ama o sistemlerde bir DAW'da denenmedi.
- Mac ve Linux'ta üretilen setler bit bit aynı olmayabilir, matematik kütüphaneleri farklı.
- Random karakterlerinin tınısı kulakla dinlenmedi; bas, lead ve pad farkı ölçümle doğrulandı.
- Gerçek pencere testinde (`Device.aNewPatchNeverBlocksTheWindow`, elle çalıştırılır) arada tek bir kare 16 ms sınırını aşıyor (18–24 ms). Yakalanan örnekte bizim işimiz 10,4 ms, kalanı sistemin bekletmesiydi. Sınır gevşetilmedi.
- Cubase'de açılış ve çalma denenmedi. VST3'ü bir test programı host gibi yüklüyor.
- Standalone penceresinin açıldığı ve boyutu görüldü, ekran kaydı izni olmadığı için fotoğrafı çekilemedi. Görünüm, aynı arayüzün program içi görüntüsünden incelendi.
- `SMARTSYNTH_BUILD_LEGACY=ON` yalnızca yapılandırıldı, V1–V3 derlenmedi.
