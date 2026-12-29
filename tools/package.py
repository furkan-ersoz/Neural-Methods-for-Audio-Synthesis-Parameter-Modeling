"""Makes the download for one platform from a finished build and tries it: unpacks the zip into a new folder and runs a real
search with the model and the ONNX Runtime that are inside the unpacked plugin.

    python tools/package.py BUILD OUT        (after the target SynthV4Package)
"""
import json, os, platform, shutil, subprocess, sys, tempfile
from pathlib import Path

root, build, out = Path(__file__).resolve().parents[1], Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
system = {"Darwin": "macOS-arm64", "Windows": "Windows-x64", "Linux": "Linux-x64"}[platform.system()]
mac, windows = system.startswith("macOS"), system.startswith("Windows")
exe = ".exe" if windows else ""
artefacts = build / "synths/SynthV4/SynthV4Plugin_artefacts/Release"
name = f"Neuroscillator-{system}"
folder = out / name
shutil.rmtree(folder, ignore_errors=True)
folder.mkdir(parents=True)


def copy(source, target):
    if mac:
        subprocess.run(["ditto", source, target], check=True)
    elif source.is_dir():
        shutil.copytree(source, target)
    else:
        shutil.copy2(source, target)


copy(artefacts / "VST3/SynthV4.vst3", folder / "SynthV4.vst3")
if mac:
    copy(artefacts / "AU/SynthV4.component", folder / "SynthV4.component")
    copy(artefacts / "Standalone/SynthV4.app", folder / "SynthV4.app")
else:
    copy(artefacts / "Standalone", folder / "Standalone")
onnx = next(p for p in [Path(os.environ.get("ONNX_RUNTIME_DIR") or "none"), *build.glob("onnxruntime/onnxruntime-*")] if (p / "ThirdPartyNotices.txt").exists())
shutil.copy(onnx / "ThirdPartyNotices.txt", folder / "ONNXRuntime-ThirdPartyNotices.txt")
for text in ("LICENSE", "THIRD_PARTY_NOTICES.txt"):
    shutil.copy(root / text, folder / (text if "." in text else text + ".txt"))
shutil.copy(root / f"tools/install/{system.split('-')[0]}.txt", folder / "INSTALL.txt")

archive = out / f"{name}.zip"
archive.unlink(missing_ok=True)
if mac:
    subprocess.run(["ditto", "-c", "-k", "--keepParent", folder, archive], check=True)
elif windows:
    shutil.make_archive(str(out / name), "zip", out, name)
else:
    subprocess.run(["zip", "-qry", archive, name], cwd=out, check=True)  # keeps the executable bits
print(f"{archive.name}: {archive.stat().st_size / 1e6:.1f} MB")

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
    place = Path(temporary)
    if mac:
        subprocess.run(["ditto", "-x", "-k", archive, place], check=True)
    elif windows:
        shutil.unpack_archive(archive, place)
    else:
        subprocess.run(["unzip", "-q", archive, "-d", place], check=True)
    tools = build / "synths/SynthV4"
    sound = place / "target.wav"
    (place / "jobs").write_text(f"wav {sound} 4\npatch osc_a_table=0 osc_a_position=50 osc_a_unison=12 osc_a_level=-8 filter_cutoff=1800 filter_resonance=25 env1_attack=8 env1_decay=700 env1_sustain=40 env1_release=300\nnotes 0:1.4:57:100\n")
    subprocess.run([tools / f"SynthV4Play{exe}", "play", place / "jobs"], check=True)
    (place / "search").write_text(f"-1 1 {sound}\n")
    unpacked = place / name
    inside = {"VST3": next((unpacked / "SynthV4.vst3/Contents").glob("MacOS" if mac else "x86_64-*"))}
    inside["Standalone"] = unpacked / "SynthV4.app/Contents/MacOS" if mac else unpacked / "Standalone"
    if mac:
        inside["AU"] = unpacked / "SynthV4.component/Contents/MacOS"
    for kind, binaries in inside.items():
        searcher = binaries / f"SynthV4Match{exe}"  # beside the plugin, so it finds the model and the library the plugin's way
        shutil.copy2(tools / f"SynthV4Match{exe}", searcher)
        done = subprocess.run([searcher, "bundled", place / "search"], capture_output=True, text=True)
        if done.returncode:
            sys.exit(f"{kind}: {done.stderr}")
        found = json.loads(done.stdout)
        db = found["candidates"][found["best"]]["db"]
        print(f"{kind}: note {found['detected']}, best of {len(found['candidates'])} candidates {db:.2f} dB, {sum(found['took']):.1f} s")
        if found["detected"] != 57 or not db < 6:
            sys.exit(f"{kind}: the search did not find a near patch")
shutil.rmtree(folder)
