"""Writes THIRD_PARTY_NOTICES.txt from the licence files of the code that is really built in.

    python tools/notices.py ONNX_RUNTIME_FOLDER
"""
import re, sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
modules, onnx = root / "libs/JUCE/modules", Path(sys.argv[1])
version = re.search(r"project\(JUCE VERSION ([\d.]+)", (root / "libs/JUCE/CMakeLists.txt").read_text())[1]
sdk = modules / "juce_audio_processors_headless/format_types/VST3_SDK"
vst3 = re.search(r'kVstVersionString\s+"VST ([\d.]+)"', (sdk / "pluginterfaces/vst/vsttypes.h").read_text())[1]
parts = [
    (f"JUCE {version}", "https://juce.com", "Used under the JUCE 8 End User Licence Agreement (not under the AGPLv3): https://juce.com/legal/juce-8-licence/\nCopyright (c) Raw Material Software Limited"),
    (f"VST 3 SDK {vst3}", "https://github.com/steinbergmedia/vst3sdk", sdk / "LICENSE.txt"),
    ("AudioUnitSDK (macOS)", "https://github.com/apple/AudioUnitSDK", modules / "juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt"),
    ("FLAC", "https://xiph.org/flac/", modules / "juce_audio_formats/codecs/flac/Flac Licence.txt"),
    ("Ogg Vorbis", "https://xiph.org/vorbis/", modules / "juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt"),
    ("jpeglib", "https://ijg.org", modules / "juce_graphics/image_formats/jpglib/README"),
    ("pnglib", "http://www.libpng.org", modules / "juce_graphics/image_formats/pnglib/LICENSE"),
    ("zlib", "https://zlib.net", modules / "juce_core/zip/zlib/README"),
    ("HarfBuzz", "https://harfbuzz.github.io", modules / "juce_graphics/fonts/harfbuzz/COPYING"),
    ("SheenBidi", "https://github.com/Tehreer/SheenBidi", modules / "juce_graphics/unicode/sheenbidi/LICENSE"),
    (f"ONNX Runtime {(onnx / 'VERSION_NUMBER').read_text().strip()}", "https://github.com/microsoft/onnxruntime", onnx / "LICENSE"),
]
line = "=" * 100
text = ["Neuroscillator / SynthV4: third-party notices", "", "The built programs contain the parts below. ONNX Runtime contains further parts of its own; their notices are in",
        "ONNXRuntime-ThirdPartyNotices.txt, as shipped by Microsoft.", ""]
text += [f"  - {name}, {link}" for name, link, _ in parts]
for name, link, licence in parts:
    text += ["", line, f"{name}\n{link}", line, "", licence if isinstance(licence, str) else licence.read_text(encoding="utf-8", errors="replace").strip()]
(root / "THIRD_PARTY_NOTICES.txt").write_text("\n".join(text) + "\n", encoding="utf-8")
print(version, vst3, len(parts), "parts")
