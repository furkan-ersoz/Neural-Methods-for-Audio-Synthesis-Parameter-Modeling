# Neuroscillator

Give it a sound, get back a synthesizer patch you can play and edit. Neuroscillator is a synth plugin (SynthV4, written in C++) with a flow matching model inside: the network proposes sixteen patches for a target sound, and the synth itself plays them all to find the nearest one.

**[Listen to it, play it in your browser, and read how it works →](https://furkanersoz.com/projects/neural-synth-sound-matching/)**

![The plugin searches while chords play, then the knobs move to the patch it found](docs/search.gif)

## Download

| Platform | Contents | Tested |
| --- | --- | --- |
| [macOS, Apple silicon](https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling/releases/latest/download/Neuroscillator-macOS-arm64.zip) (macOS 14 or newer) | AU, VST3, standalone | automatic tests, `auval` and pluginval; not yet in a DAW |
| [Windows, x64](https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling/releases/latest/download/Neuroscillator-Windows-x64.zip) | VST3, standalone | on a build server, with pluginval; not yet in a DAW |
| [Linux, x64](https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling/releases/latest/download/Neuroscillator-Linux-x64.zip) (glibc 2.35 or newer) | VST3, standalone | on a build server, with pluginval; not yet in a DAW |

There is no build for Intel Macs, because ONNX Runtime no longer ships one. The model is inside every package; nothing else is downloaded and no sound leaves your computer.

| | AU | VST3 |
| --- | --- | --- |
| macOS | `~/Library/Audio/Plug-Ins/Components` | `~/Library/Audio/Plug-Ins/VST3` |
| Windows | | `C:\Program Files\Common Files\VST3` |
| Linux | | `~/.vst3` |

The files are not notarised by Apple or signed for Windows. `INSTALL.txt` in each package has the steps for the first start. Your DAW shows the plugin as **SynthV4** by SmartSynth. Checksums are in `SHA256SUMS` next to the files.

## How it works

```mermaid
flowchart LR
  A[Target sound<br/>4 s, mono] --> B[Log-mel<br/>128 bands]
  B --> C[Transformer<br/>encoder]
  N[Detected note] --> C
  C --> D[Flow matching decoder<br/>32 steps, guidance 2]
  D --> E[16 candidate<br/>patches]
  E --> F[Synth engine<br/>plays all 16]
  F --> G[Nearest one<br/>by log-mel distance]
  A -.-> G
  G --> H[47 knobs]
```

![The plugin window](docs/synthv4.png)

- **Synth:** two wavetable oscillators (eight tables, warp, FM), noise, filter, two envelopes, two LFOs, delay, reverb; 47 parameters, 16 voices. Plain C++17 without JUCE; JUCE is only used for the plugin and its window.
- **Model:** 14.5 million weights, trained on 300,000 sounds of this synth, exported to ONNX.
- **Search:** about three seconds on an Apple M2, longer on slower computers, in the background, while the synth keeps playing.

## Results

Distance is the mean difference of two log-mel spectrograms in dB. Lower is better.

**Recordings the model has nothing to do with.** Compared with the best of 16 random patches, because trying sixteen times helps by itself.

| | found patch | best of 16 random | found is nearer |
| --- | --- | --- | --- |
| 8 sounds from Freesound | **6.27** | 8.29 | 8 of 8 |
| 200 notes from the NSynth test set (16 kHz) | **6.39** | 10.10 | 188 of 200 |

**1000 unseen sounds of the synth itself.** The played note is given to the model.

| | mean | median |
| --- | --- | --- |
| Nearest of 300,000 training clips | **4.65** | 4.27 |
| Flow model, best of 16 | 4.75 | **3.98** |
| Regression model, one answer | 5.90 | 5.03 |
| Flow model, one answer | 7.07 | 5.67 |
| Average patch | 18.86 | 19.08 |
| Random patch | 21.44 | 20.50 |

**Audio while searching** (Apple M2, 44.1 kHz, 62 seconds per row, a test program that works like a sound card):

| | block | budget | median | longest | too late |
| --- | --- | --- | --- | --- | --- |
| Playing only | 64 | 1.45 ms | 0.04 ms | 0.21 ms | 0 of 42,721 |
| Playing only | 128 | 2.90 ms | 0.07 ms | 0.24 ms | 0 of 21,360 |
| Playing only | 256 | 5.80 ms | 0.16 ms | 0.85 ms | 0 of 10,680 |
| Playing and searching | 64 | 1.45 ms | 0.13 ms | 0.91 ms | 0 of 42,721 |
| Playing and searching | 128 | 2.90 ms | 0.30 ms | 0.95 ms | 0 of 21,360 |
| Playing and searching | 256 | 5.80 ms | 0.58 ms | 2.75 ms | 0 of 10,680 |
| 16 voices and searching | 64 | 1.45 ms | 0.14 ms | 0.42 ms | 0 of 42,721 |
| 16 voices and searching | 128 | 2.90 ms | 0.28 ms | 0.70 ms | 0 of 21,360 |
| 16 voices and searching | 256 | 5.80 ms | 0.57 ms | 1.62 ms | 0 of 10,680 |

The numbers come from `evidence/` and `ml/results/300k/`.

## Limits

- It matches one note of one sound. Phrases, chords and mixes are outside of what it learned.
- It hears the first 4 seconds.
- NSynth's vocal notes, 19 of 20 from one synthetic voice, are its weakest family: 14.2 dB on average.
- Pitch detection found no note in 6 of the 8 Freesound sounds; then the search assumes middle C. On NSynth it was right for 132 of 200 notes, and a wrong note is used as it is.
- On sounds of its own synth it is on par with looking up the nearest training clip, not clearly better.
- The search is not real time. Only the audio engine is.

## Build it

CMake 3.22 or newer, a C++17 compiler and Python 3 with numpy. ONNX Runtime 1.26.0 is downloaded and checked by its SHA-256.

```bash
git clone https://github.com/furkan-ersoz/Neural-Methods-for-Audio-Synthesis-Parameter-Modeling.git neuroscillator
cmake -S neuroscillator -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

- On Windows use a short build folder such as `C:/b`. JUCE's paths are long and the compiler stops at 250 characters.
- On Linux JUCE needs the packages listed in [the workflow](.github/workflows/release.yml).
- `python tools/package.py build dist` makes the packages of the release page and runs one real search with each plugin from the unpacked files.
- `bash synths/SynthV4/Web/build.sh out` compiles the engine to WebAssembly (needs Emscripten).

**Train it again:** [ml/README.md](ml/README.md) (in Turkish) has the commands for the data, the training and the measurements. The published model took 110 minutes on one RTX 3090.

## Folders

| | |
| --- | --- |
| `synths/SynthV4/Engine` | the synth, without JUCE |
| `synths/SynthV4/Plugin` | plugin, window, target sound, search |
| `synths/SynthV4/Random` | the Random button's five characters; `DataGen` draws the training data |
| `synths/SynthV4/DataGen` | makes labelled training sets |
| `synths/SynthV4/model` | the trained model ([model card](synths/SynthV4/model/README.md)) |
| `synths/SynthV4/Web` | the browser build |
| `synths/SynthV4/Tests` | tests, and the tools behind the measurements |
| `ml` | training, evaluation, export and results |
| `evidence` | scripts and results behind the numbers on this page |
| `Notlar` | working notes and decisions (in Turkish) |
| `synths/SynthV1` to `SynthV3`, `NeuralNetworks`, `DataGenerator` | archive of the earlier versions, not built by default |

## Licence

Copyright © 2026 Furkan Ersöz. All rights reserved. You may read the code, build it to study it, and use the released programs for personal, non-commercial purposes. Commercial use, redistribution, modified versions, and using the code or the model in other products or for training need written permission. The terms are in [LICENSE](LICENSE); the parts by others are in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

## References

- B. Hayes, C. Saitis, G. Fazekas: [Audio synthesizer inversion in symmetric parameter spaces with approximately equivariant flow matching](https://arxiv.org/abs/2506.07199), 2025
- Y. Lipman, R. T. Q. Chen, H. Ben-Hamu, M. Nickel, M. Le: [Flow Matching for Generative Modeling](https://arxiv.org/abs/2210.02747), 2022
- J. Ho, T. Salimans: [Classifier-Free Diffusion Guidance](https://arxiv.org/abs/2207.12598), 2022
- W. Peebles, S. Xie: [Scalable Diffusion Models with Transformers](https://arxiv.org/abs/2212.09748), 2022
- Y. Gong, Y.-A. Chung, J. Glass: [AST: Audio Spectrogram Transformer](https://arxiv.org/abs/2104.01778), 2021

**Sounds used for the measurements** (none of them is in this repository): the [NSynth dataset](https://magenta.tensorflow.org/datasets/nsynth) by Google Magenta, CC BY 4.0, and from Freesound:

- [107 jingle bells](https://freesound.org/people/josefpres/sounds/888506/) by josefpres, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- [Level Clear 2](https://freesound.org/people/CAT-FOX_ALEX/sounds/888523/) by CAT-FOX_ALEX, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- [Cricket 1.wav](https://freesound.org/people/deleted_user_2104797/sounds/164482/) by deleted_user_2104797, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- [Glass Break](https://freesound.org/people/unfa/sounds/221528/) by unfa, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- [powerbelch2.wav](https://freesound.org/people/plingativator/sounds/101166/) by plingativator, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
- [F# phrase on Native American Flute](https://freesound.org/people/skylarjulian/sounds/558999/) by skylarjulian, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- [KICK 9 C.wav](https://freesound.org/people/music128bar/sounds/678632/) by Music128bar, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
- [Jumpscare (Harrowing)](https://freesound.org/people/SilverIllusionist/sounds/887846/) by SilverIllusionist, [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)
