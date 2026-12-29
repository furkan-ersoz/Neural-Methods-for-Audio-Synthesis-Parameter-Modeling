# Model card: SynthV4 patch search, flow-300000

**What it does.** Takes 4 seconds of mono sound at 44.1 kHz and a MIDI note, and proposes patches for the SynthV4 synth: 47 parameters and the length of the note.

| | |
| --- | --- |
| Architecture | log-mel (128 bands, 30 Hz to 20 kHz, 10 ms hop) → transformer encoder (4 layers, width 384, 6 heads, 16 × 16 patches) → flow matching decoder (4 layers, width 256, 4 heads, one token per parameter, AdaLN-Zero) |
| Weights | 14,479,179 |
| Sampling | 32 Euler steps, classifier-free guidance 2, 16 candidates; the synth plays them and the nearest by log-mel distance wins |
| Training data | 300,000 clips made by this synth (character DataGen, notes 24 to 84, note length 0.2 to 3 s), no recordings and no third-party sounds |
| Training | batch 128, learning rate 3e-4, weights averaged (EMA 0.999), best validation loss at step 86,000 of 140,000; 110 minutes on one RTX 3090 |
| Files | `encoder.onnx`, `flow_step.onnx`, `decode.onnx`, `distance.onnx` (opset 18, 60 MB together), `model.json` |

## Results

Mean log-mel distance in dB, lower is better. The full tables are in [ml/results/300k/RAPOR.md](../../../ml/results/300k/RAPOR.md) and [evidence/results](../../../evidence/results).

| Test | Found | Baseline |
| --- | --- | --- |
| 1000 unseen clips of the synth, true note given | 4.75 (median 3.98) | 4.65 (4.27): nearest of the 300,000 training clips |
| 8 recordings from Freesound | 6.27 | 8.29: best of 16 random patches |
| 200 notes of the NSynth test set | 6.39 | 10.10: best of 16 random patches |

## Limits

- One note of one sound. Phrases, chords, mixes and speech are outside of the training data.
- Trained without noise, room or microphone colour, so recordings are harder than synth sounds. NSynth's vocal notes (19 of 20 from one synthetic voice) average 14.2 dB.
- It depends on the note it is given. The plugin's pitch detector named the right note for 132 of 200 NSynth notes, but only 3 of 20 flutes.
- Coarse tuning, oscillator A's position, warp and fine tuning, the filter's resonance and drive, the quieter oscillator and the second LFO are mostly not recovered.
- Validation loss rises after step 86,000: more steps on the same data do not help.
- The parameters only mean something in SynthV4 with the engine of commit `5d36a22` or a later one that sounds the same.

## Use

Part of the Neuroscillator software, all rights reserved. Personal, non-commercial use with the plugin is free; anything else, including training on the model or its files, needs written permission. See [LICENSE](../../../LICENSE).
