"""The filmed run of SynthV4Realtime as a video: every painted frame at the moment it was painted, with the recorded sound.

    python evidence/film.py RUN OUT_FOLDER      RUN.bgra, RUN.f32 and RUN.json -> run.mp4, run.gif, run.webp, run.png
"""
import json, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image

run, out = sys.argv[1], Path(sys.argv[2])
t = json.loads(Path(run + ".json").read_text())
w, h = t["width"], t["height"]
frames = np.memmap(run + ".bgra", np.uint8, "r").reshape(-1, h, w, 4)
painted = np.array([r[0] for r in t["rows"]])
assert len(painted) == len(frames)
FPS, sound = 30, np.fromfile(run + ".f32", "<f4")
gain = min(12.0, -1 - 20 * np.log10(np.abs(sound).max()))
common = ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "bgra", "-s", f"{w}x{h}", "-r", str(FPS), "-i", "-"]
jobs = [subprocess.Popen(common + extra, stdin=subprocess.PIPE) for extra in (
    ["-f", "f32le", "-ar", "44100", "-ac", "2", "-i", run + ".f32", "-af", f"volume={gain:.3f}dB", "-c:v", "libx264", "-preset", "slow", "-crf", "21", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k", "-shortest", "-movflags", "+faststart", str(out / "run.mp4")],
    ["-vf", "trim=1.2:9.2,setpts=PTS-STARTPTS,fps=12,scale=800:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=96:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle", str(out / "run.gif")])]
for k in range(int(t["seconds"] * FPS)):
    i = max(0, int(np.searchsorted(painted, k / FPS, "right")) - 1)
    data = frames[i].tobytes()
    for j in jobs:
        if not j.stdin.closed:
            try:
                j.stdin.write(data)
            except BrokenPipeError:  # the GIF ends before the video
                j.stdin.close()
for j in jobs:
    if not j.stdin.closed:
        j.stdin.close()
    if j.wait():
        raise SystemExit("ffmpeg failed")
picture = lambda at: Image.fromarray(np.array(frames[int(np.searchsorted(painted, at))])[..., [2, 1, 0]])
picture(4.0).save(out / "run.webp", quality=80, method=6)
picture(float(t["searches"][0]["done"]) + 1.2).save(out / "run.png", optimize=True)
