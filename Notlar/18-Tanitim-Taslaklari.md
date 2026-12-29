# Tanıtım taslakları

29 Aralık 2026. Hiçbiri gönderilmedi. Sayıların kaynağı: `evidence/results/` ve `ml/results/300k/RAPOR.md`. Göndermeden önce plugin'i Cubase'de dene.

Sayfa: https://furkanersoz.com/projects/neural-synth-sound-matching/

## CV için üç madde (EN)

- Built Neuroscillator, a synthesizer plugin (AU, VST3, standalone; C++17, JUCE) that finds its own patch for a target sound. A 14.5 M-parameter flow matching model proposes 16 patches, and the synth engine plays them to pick the nearest.
- Matched 8 of 8 sounds from Freesound and 188 of 200 NSynth notes better than the best of 16 random patches; the model was trained only on 300,000 sounds of the synth itself (PyTorch, ONNX Runtime).
- Kept the audio engine real-time safe: no late block in 88,608 blocks computed while the network was running (Apple M2), with allocation-free audio code, automatic tests and CI builds for macOS, Windows and Linux.

## LinkedIn (EN)

I built a synth that listens.

Give Neuroscillator a sound, and it gives you back a patch you can play and edit. A neural network proposes sixteen patches, the synth plays all of them, and the nearest one wins. The sound keeps running the whole time.

What I am happiest about is not the network. The previous version did not work, and measuring why was the turning point: one line in the FFT code made the model hear everything an octave too low. So for V4 I started again from an empty engine and measured every part.

It is not magic. On 200 notes of the NSynth test set it beat the best of sixteen random patches 188 times, and it is still weak on that set's vocal notes.

You can hear the good and the bad examples, watch what every thread does during a search, and play the synth in your browser: [link]

## LinkedIn (TR)

Dinleyen bir synth yaptım.

Neuroscillator'a bir ses veriyorsun, sana çalabileceğin ve düzenleyebileceğin bir patch veriyor. Sinir ağı on altı patch öneriyor, synth hepsini çalıyor, en yakını kazanıyor. Bu sırada ses hiç kesilmiyor.

En çok sevindiğim kısım ağın kendisi değil. Önceki sürüm işini yapmıyordu ve dönüm noktası nedenini ölçmek oldu: FFT kodundaki tek bir satır yüzünden model her sesi bir oktav pes duyuyordu. V4'e boş bir motorla başladım ve her parçayı ölçtüm.

Sihir değil. NSynth test setinden 200 notanın 188'inde on altı rastgele patch'in en iyisini geçti; o setin vokal notalarında hâlâ zayıf.

İyi ve kötü örnekleri dinleyebilir, arama sırasında her thread'in ne yaptığını görebilir, synth'i tarayıcında çalabilirsin: [bağlantı]

## JUCE forumu (EN)

**Neuroscillator: a synth that searches for its own patch (JUCE 8, ONNX Runtime)**

Hi all, I have released a synth plugin that finds a patch for a target sound. The engine is plain C++17; JUCE does the plugin, the window and the file handling.

Some parts that may interest people here:

- Inference runs in a background job with ONNX Runtime. The plugin opens its own copy of the library by full path, so it cannot clash with another plugin's version.
- I wrote a small test host that calls `processBlock` from a real-time thread and records every block and every thread's CPU time while the editor is painted. On an M2 there was no late block during searches; the interactive timeline is on the page.
- The editor reads engine data through a lock-free triple buffer.
- The same engine compiles to WebAssembly, so you can play it on the page.

macOS (Apple silicon), Windows and Linux builds are free for personal, non-commercial use. All builds pass pluginval on CI, but none has been tried in a DAW yet [güncelle: Cubase denemesinden sonra], so reports are very welcome.

[link]

## KVR duyurusu (EN)

**Neuroscillator 4.0.0: free wavetable synth that turns a sound into a patch**

Drop a short sound on the plugin, wait a few seconds (about three on an Apple M2), and it sets its own knobs to come as close as it can. Everything stays editable.

- Two wavetable oscillators with warp and FM, filter, two envelopes, two LFOs, delay, reverb, 16 voices
- 30 presets, and a Random button with five characters
- AU and VST3 for macOS (Apple silicon), VST3 for Windows and Linux, standalone everywhere
- Works offline, free for personal, non-commercial use

It works best on single notes with one clear sound. Phrases are difficult. Not notarised yet; the package explains the first start.

[link]

## Bir işverene kısa mesaj (EN)

Hi [name],

I am a computer engineer and musician, and I build audio software. My current project is a synthesizer plugin with a neural network inside: you give it a sound and it finds a patch that comes close. [I built the C++ engine, the training pipeline and the measurements together with Claude Code.]

This page shows how it works, including where it fails, and you can play the synth in the browser: [link]

I would be glad to talk if [team / product] could use someone who works on both the DSP and the ML side.

Best,
Furkan Ersöz

> Köşeli ayraçtaki cümleyi kendi payına göre düzelt. V4'ün kodu Claude Code ile birlikte yazıldı; mülakatta sorulursa hazırlıklı ol.
