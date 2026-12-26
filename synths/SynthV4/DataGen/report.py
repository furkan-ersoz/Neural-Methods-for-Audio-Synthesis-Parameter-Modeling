"""Bir setin tek sayfalık özeti: python report.py SET [--out report.png]"""
import argparse
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from reader import Dataset

BLUE, INK, MUTED, LINE, SURFACE = "#257de0", "#191919", "#666666", "#dddddd", "#ffffff"
CAUSES = {"slow_attack": "yavaş attack", "filter": "filtre kesiyor", "level_modulation": "seviye modülasyonu", "other": "diğer", "too_low": "30 Hz altı"}


def switched_on(data, values):
    """Modülün sesi etkilediği klipler; kapalıyken parametreleri varsayılanda durur ve grafiğe girmez."""
    col = {name: values[:, i] for i, name in enumerate(data.params)}
    low = {p["id"]: p["min"] for p in data.manifest["params"]}
    fm = next(p["choices"].index("FM") for p in data.manifest["params"] if p["id"] == "osc_a_warp_type")
    osc_b = col["osc_b_level"] > low["osc_b_level"]
    return {
        "osc_a": col["osc_a_level"] > low["osc_a_level"],
        "osc_b": osc_b,
        "noise": col["noise_level"] > low["noise_level"],
        "filter": col["filter_type"] > 0,
        "env1": np.ones(len(values), bool),
        "env2": (col["env2_amount"] != 0) & (col["env2_target"] > 0),
        "lfo1": (col["lfo1_amount"] > 0) & (col["lfo1_target"] > 0),
        "lfo2": (col["lfo2_amount"] > 0) & (col["lfo2_target"] > 0),
        "delay": col["delay_mix"] > 0,
        "reverb": col["reverb_mix"] > 0,
    }, {"osc_a warp": col["osc_a_warp_type"] > 0, "osc_b warp": osc_b & (col["osc_b_warp_type"] > 0),
        "B kapalıyken FM": ~osc_b & (col["osc_a_warp_type"] == fm)}  # B duyulmaz ama varsayılan ayarıyla A'yı değiştirir


def style(ax, title):
    ax.set_title(title, fontsize=7.5, color=INK, loc="left", pad=3)
    ax.tick_params(labelsize=6, colors=MUTED, length=0, pad=2)
    ax.spines[:].set_visible(False)
    ax.spines["bottom"].set(visible=True, color=LINE, linewidth=0.8)


def columns(ax, counts, labels=None):
    ax.bar(range(len(counts)), counts, width=0.82, color=BLUE)
    ax.set_yticks([])
    ax.set_ylim(0, max(1, max(counts)) * 1.12)
    ax.set_xlim(-0.6, len(counts) - 0.4)
    if labels is not None:
        ax.set_xticks([p for p, _ in labels], [t for _, t in labels])


def rows(ax, names, shares, texts):
    ax.barh(range(len(names)), shares, height=0.62, color=BLUE)
    ax.set_yticks(range(len(names)), names, color=INK)
    ax.invert_yaxis()
    ax.set_xticks([])
    ax.set_xlim(0, max([*shares, 1e-9]) * 1.25)
    ax.spines["bottom"].set_visible(False)
    for i, (share, text) in enumerate(zip(shares, texts)):
        ax.text(share, i, " " + text, va="center", fontsize=6.5, color=INK)


def short(x):
    return f"{x / 1000:.3g}k" if abs(x) >= 1000 else f"{x:.3g}"


def turkish(x, digits=1):
    return f"{x:.{digits}f}".replace(".", ",")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder")
    parser.add_argument("--out")
    args = parser.parse_args()
    data = Dataset(args.folder)
    m, labels, rejects = data.manifest, data.labels, data.rejects
    values, knobs = labels["values"], labels["knobs"]
    on, extra = switched_on(data, values)
    drawn = len(labels) + len(rejects)
    causes, low = data.reject_counts, data.reject_counts.get("too_low", 0)
    share = lambda n: f"{n} tanesi (%{turkish(100 * n / drawn)})"
    seconds = m["clip_samples"] / m["sample_rate"]

    head = f"{m['synth']} veri seti, {len(data)} klip"
    text = (f"{seconds:g} sn, {turkish(m['sample_rate'] / 1000)} kHz, {'mono' if m['channels'] == 1 else 'stereo'}, karakter {m['character']}, seed {m['seed']}, sürüm {m['git_commit'][:10]}{'-dirty' if 'dirty' in m['git_commit'] else ''}\n"
            f"Çekilen {drawn} adayın {share(len(rejects) - low)} sessiz, {share(low)} çok pes olduğu için elendi. Bir klip için en çok {labels['rejected'].max()} aday elendi.")
    print(head + "\n" + text)
    print("Eleme nedenleri: " + ", ".join(f"{CAUSES[c]} {n}" for c, n in causes.items()))
    print("Açık modüller: " + ", ".join(f"{k} {100 * v.mean():.0f}%" for k, v in {**on, **extra}.items()))
    print(f"Ham seviye: ortanca {np.median(labels['level']):.1f} dBFS, %5 {np.percentile(labels['level'], 5):.1f}, %95 {np.percentile(labels['level'], 95):.1f}")
    print(f"Kazanç: ortanca {np.median(20 * np.log10(labels['gain'])):.1f} dB, en çok {20 * np.log10(labels['gain'].max()):.1f} dB")

    plt.rcParams["font.family"] = "DejaVu Sans"
    fig = plt.figure(figsize=(16.5, 12.4), facecolor=SURFACE)
    lines = -(-len(m["params"]) // 9)
    grid = fig.add_gridspec(1 + lines, 9, left=0.045, right=0.985, top=0.895, bottom=0.045, hspace=0.85, wspace=0.18, height_ratios=[1.7] + [1] * lines)
    fig.text(0.045, 0.968, head, fontsize=16, color=INK, weight="bold")
    fig.text(0.045, 0.927, text, fontsize=9, color=MUTED, linespacing=1.6)

    top = grid[0, :].subgridspec(1, 5, wspace=0.42, width_ratios=[1.1, 1, 1, 1, 1])
    ax = fig.add_subplot(top[0])
    rows(ax, [k for k in on], [v.mean() for v in on.values()], [f"%{100 * v.mean():.0f}" for v in on.values()])
    style(ax, "Açık olduğu klipler")
    ax.spines["bottom"].set_visible(False)
    ax = fig.add_subplot(top[1])
    low, high = m["note_range"]
    columns(ax, np.bincount(labels["note"] - low, minlength=high - low + 1), [(n - low, str(n)) for n in range(low, high + 1, 12)])
    style(ax, "Nota (MIDI)")
    ax = fig.add_subplot(top[2])
    columns(ax, np.histogram(labels["duration"], 20, m["note_seconds"])[0], [(-0.5, "0,2"), (9.5, "1,6"), (19.5, "3,0")])
    style(ax, "Nota süresi (sn)")
    ax = fig.add_subplot(top[3])
    edges = np.arange(np.floor(labels["level"].min() / 2) * 2, np.ceil(labels["level"].max() / 2) * 2 + 2.1, 2)
    columns(ax, np.histogram(labels["level"], edges)[0], [(i - 0.5, f"{e:.0f}") for i, e in enumerate(edges) if e % 10 == 0])
    style(ax, "Kazançtan önceki seviye (dBFS, en gür 400 ms)")
    ax = fig.add_subplot(top[4])
    rows(ax, [CAUSES[c] for c in causes], [n / max(1, len(rejects)) for n in causes.values()], [str(n) for n in causes.values()])
    style(ax, f"Eleme nedenleri ({len(rejects)} aday)")
    ax.spines["bottom"].set_visible(False)

    fig.text(0.045, grid[1, 0].get_position(fig).y1 + 0.024, "Parametreler: knob boyunca klip sayısı, yalnızca modülün açık olduğu kliplerde. Yatay eksen gerçek birimde, her grafiğin yüksekliği kendi ölçeğinde.", fontsize=9, color=MUTED)
    for i, p in enumerate(m["params"]):
        ax = fig.add_subplot(grid[1 + i // 9, i % 9])
        use = on[p["module"]]
        if "choices" in p:
            columns(ax, np.bincount(values[use, i].astype(int), minlength=len(p["choices"])), [(k, c.replace("Osc ", "").replace("Position", "Pos")) for k, c in enumerate(p["choices"])])
            ax.tick_params(axis="x", rotation=40, pad=0)
        else:
            whole = p["id"].endswith("_coarse")  # yarım ton başına bir sütun
            bins = int(p["max"] - p["min"]) + 1 if whole else 20
            columns(ax, np.histogram(values[use, i] if whole else knobs[use, i], bins, (p["min"] - 0.5, p["max"] + 0.5) if whole else (0, 1))[0],
                    [(-0.5, short(p["min"])), (bins - 0.5, short(p["max"]))])
        style(ax, p["id"])
        if "choices" in p:
            ax.tick_params(axis="x", labelsize=5.5)

    out = Path(args.out) if args.out else data.folder / "report.png"
    fig.savefig(out, dpi=130, facecolor=SURFACE)
    print(f"Grafik: {out}")


if __name__ == "__main__":
    main()
