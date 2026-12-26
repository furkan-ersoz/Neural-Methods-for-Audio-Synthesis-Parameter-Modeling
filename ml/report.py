import html
import wave

import numpy as np

EACH = 10


def write_wav(path, sound, rate):
    with wave.open(str(path), "wb") as f:
        f.setnchannels(sound.shape[0])
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(np.ascontiguousarray(sound.T, "<i2").tobytes())


def table(head, rows):
    cell = lambda tag, x: f"<{tag}>{x}</{tag}>"
    return "<table><tr>" + "".join(cell("th", h) for h in head) + "</tr>" + "".join("<tr>" + "".join(cell("td", x) for x in r) + "</tr>" for r in rows) + "</table>"


def write_report(folder, summary, distance, target, play, note, rate):
    show = lambda x, digits=2: "–" if x is None else f"{x:.{digits}f}"
    order = np.argsort(distance, kind="stable")
    n = min(EACH, len(order) // 3)
    middle = len(order) // 2 - n // 2
    groups = [("en iyi", order[:n]), ("orta", order[middle:middle + n]), ("en kötü", order[len(order) - n:])]
    examples = []
    for group, rows in groups:
        for k, (i, guess) in enumerate(zip(rows, play(rows))):
            stem = f"{group.replace(' ', '-').replace('ö', 'o').replace('ü', 'u')}-{k + 1:02d}-klip{i}"
            write_wav(folder / f"{stem}-hedef.wav", target[i], rate)
            write_wav(folder / f"{stem}-tahmin.wav", guess, rate)
            player = lambda kind: f'<audio controls preload="none" src="{stem}-{kind}.wav"></audio>'
            examples.append([group, i, note[i], show(float(distance[i])), player("hedef"), player("tahmin")])

    sound = sorted(summary["sound"].items(), key=lambda x: x[1]["mel"])
    parts = [f"<h1>{html.escape(summary['model'])}, {summary['step']}. adım{', EZBER: modelin eğitimde gördüğü klipler' if summary['memorised'] else ''}</h1>",
             f"<p>{summary['clips']} test klibi, {summary['train_clips']} eğitim klibi. Düşük uzaklık iyidir. Etkisiz parametreler sayılmaz.</p>",
             "<h2>Ses</h2>", table(["", "log-mel (dB)", "ortanca", "spektral", "sessiz çıkan"],
                                   [[html.escape(k), show(v["mel"]), show(v["mel_median"]), show(v["spectral"], 3), v["silent"]] for k, v in sound])]
    models = summary["parameters"]
    first = next(iter(models.values()))
    parts += ["<h2>Parametreler</h2><div class=side>",
              table(["sürekli", "klip"] + [f"{html.escape(m)}<br>R² / MAE" for m in models],
                    [[k, v["count"]] + [f"{show(m['numbers'][k]['r2'])} / {show(m['numbers'][k]['mae'], 3)}" for m in models.values()] for k, v in first["numbers"].items()]),
              table(["seçim", "klip"] + [f"{html.escape(m)}<br>doğruluk / dengeli" for m in models],
                    [[k, v["count"]] + [f"{show(m['choices'][k]['accuracy'])} / {show(m['choices'][k]['balanced'])}" for m in models.values()] for k, v in first["choices"].items()]),
              "</div><h2>Dinle</h2>", table(["", "klip", "nota", "dB", "hedef", "tahmin"], examples)]
    style = ("body{font:14px system-ui;margin:24px;color:#222}h1{font-size:20px}h2{font-size:16px;margin-top:24px}table{border-collapse:collapse}"
             "td,th{padding:3px 10px;border-bottom:1px solid #ddd;text-align:left}.side{display:flex;gap:32px;align-items:flex-start;flex-wrap:wrap}audio{height:28px}")
    (folder / "rapor.html").write_text(f'<!doctype html><html lang="tr"><meta charset="utf-8"><title>SynthV4 ölçüm</title><style>{style}</style>{"".join(parts)}</html>', encoding="utf-8")
