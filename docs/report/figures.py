"""Figures of the technical report, from the files behind the numbers:  python docs/report/figures.py TRACE.json OUT"""
import csv, json, sys
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

root, out = Path(__file__).resolve().parents[2], Path(sys.argv[2])
plt.rcParams.update({"font.family": "Helvetica Neue", "font.size": 8, "axes.spines.top": False, "axes.spines.right": False, "axes.edgecolor": "#888", "axes.linewidth": .6, "xtick.color": "#444", "ytick.color": "#444", "legend.frameon": False})
BLUE, ORANGE, GREY = "#2f6fc4", "#c74f1f", "#9a9a9a"

fig, axes = plt.subplots(1, 2, figsize=(6.7, 2.2))
rows = list(csv.DictReader(open(root / "ml/results/300k/flow/log.csv")))
train = np.array([[float(r["step"]), float(r["loss"])] for r in rows if r["loss"]])
train = train[:len(train) // 20 * 20].reshape(-1, 20, 2).mean(1)
val = np.array([[float(r["step"]), float(r["val_loss"])] for r in rows if r["val_loss"]])
best = val[val[:, 1].argmin()]
axes[0].plot(*train.T, color=BLUE, lw=1.2, label="training")
axes[0].plot(*val.T, color=ORANGE, lw=1.5, label="validation")
axes[0].plot(*best, "o", color=ORANGE, ms=5)
axes[0].annotate(f"step {best[0]:,.0f}", best, (0, 8), textcoords="offset points", ha="center")
axes[0].set(ylim=(.25, .6), xlabel="step", ylabel="loss", xticks=[0, 50000, 100000, 140000], xticklabels=["0", "50k", "100k", "140k"])
axes[0].legend(loc="upper right")
fam = json.loads((root / "evidence/results/listen.json").read_text())["nsynth"][::-1]
y = np.arange(len(fam))
axes[1].hlines(y, [f["found"] for f in fam], [f["random_best"] for f in fam], color="#ccc", lw=2)
axes[1].plot([f["found"] for f in fam], y, "o", color=BLUE, ms=5, label="found")
axes[1].plot([f["random_best"] for f in fam], y, "o", color=GREY, ms=5, label="best of 16 random")
axes[1].set(yticks=y, yticklabels=[f["family"] for f in fam], xlim=(0, 20), xlabel="log-mel distance, dB")
axes[1].legend(loc="lower center", bbox_to_anchor=(.45, .98), ncol=2, handletextpad=.2)
fig.tight_layout()
fig.savefig(out / "results.svg")

t = json.loads(Path(sys.argv[1]).read_text())
took = np.array(t["took_us"]) / 1000
at = np.arange(len(took)) * t["block"] / 44100
fig, ax = plt.subplots(figsize=(6.7, 1.7))
s = t["searches"][0]
ax.axvspan(s["asked"], s["done"], color=ORANGE, alpha=.12, lw=0)
ax.text((s["asked"] + s["done"]) / 2, 2.35, "search", ha="center", color=ORANGE)
ax.plot(at, took, color=BLUE, lw=.5)
ax.axhline(t["budget_us"] / 1000, color="#222", lw=1, ls="--")
ax.text(13.9, 2.42, "budget 2.90 ms", ha="right", color="#222")
ax.set(xlim=(0, 14), ylim=(0, 3.1), xlabel="seconds", ylabel="ms per block")
fig.tight_layout()
fig.savefig(out / "blocks.svg")
