Give it a sound, get back a synthesizer patch you can play and edit. First public release of the V4 synth and its model.

**[Listen, play it in the browser, and read how it works](https://furkanersoz.com/projects/neural-synth-sound-matching/)**

| File | Contents | Tested |
| --- | --- | --- |
| `Neuroscillator-macOS-arm64.zip` | AU, VST3, standalone; Apple silicon, macOS 14 or newer | tests, `auval` and pluginval, not yet in a DAW |
| `Neuroscillator-Windows-x64.zip` | VST3, standalone | tests and pluginval on a build server, not yet in a DAW |
| `Neuroscillator-Linux-x64.zip` | VST3, standalone; glibc 2.35 or newer | tests and pluginval on a build server, not yet in a DAW |

- `INSTALL.txt` in each package says where the files go and how to open them the first time. They are not notarised by Apple or signed for Windows.
- In your DAW the plugin is called **SynthV4**, by SmartSynth.
- Try it: play a note, drop a short sound with one note on **Target sound**, and wait: about three seconds on an Apple M2, longer on slower computers.
- The model is inside the packages. No sound leaves your computer.
- Known limits: one note at a time, the first 4 seconds, weak on NSynth's vocal notes, and pitch detection often fails on recordings.

Free for personal, non-commercial use. All other rights reserved, see `LICENSE.txt`.
