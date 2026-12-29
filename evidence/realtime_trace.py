"""Makes a trace of SynthV4Realtime small enough for a web page, and gives its threads their names."""
import numpy as np

STATUS = ["no model", "idle", "listening", "deciding", "playing", "done"]


def lanes(t):
    """Threads in groups. Unnamed threads: the first one is the main thread; those that appear while the candidates are
    played are the search's render threads; the others belong to ONNX Runtime once the search has opened it."""
    playing = [at for at, status, _ in t["stages"] if STATUS[status] == "playing"]
    ended = [at for at, status, _ in t["stages"] if STATUS[status] == "done"]
    asked = t["searches"][0]["asked"] if t["searches"] else 1e9
    groups = {}
    main = min((i for i, (name, first) in t["threads"].items() if not name), key=int)
    for i, (name, first) in t["threads"].items():
        if i == main:
            g = "Interface"
        elif name == "Audio":
            g = "Audio"
        elif name == "Patch search":
            g = "Search"
        elif name == "Trace":
            g = "Trace"
        elif name:
            g = "Other"
        elif any(a - 0.05 <= first <= b for a, b in zip(playing, ended)):
            g = "Candidate players"
        elif first > asked:
            g = "ONNX Runtime"
        else:
            g = "Other"
        groups[i] = g
    return groups


def squeeze(t, params, schema, bin_ms=20):
    groups = lanes(t)
    n = int(np.ceil(t["seconds"] * 1000 / bin_ms))
    order = ["Audio", "Interface", "Search", "ONNX Runtime", "Candidate players"]
    ids = [i for g in order for i in sorted((k for k in groups if groups[k] == g), key=int)]
    busy = {i: np.zeros(n) for i in ids}
    before = 0.0
    for at, _, used in t["samples"]:
        a, b = max(0, before), max(0, at)
        before = at
        for i, ms in used.items():
            if i in busy and b > a:
                first, last = int(a * 1000 / bin_ms), min(n - 1, int(b * 1000 / bin_ms))
                for k in range(first, last + 1):
                    lo, hi = max(a, k * bin_ms / 1000), min(b, (k + 1) * bin_ms / 1000)
                    busy[i][k] += ms * max(0, hi - lo) / (b - a)
    keep = [i for i in ids if busy[i].sum() > 5]
    rows = np.array(t["rows"])
    moved = [k for k in range(rows.shape[1] - 2) if np.ptp(rows[:, 2 + k]) > 0.01]
    module = {p["id"]: m["name"] for m in schema["modules"] for p in m["params"]}
    return {
        **{k: t[k] for k in ("machine", "cores", "os", "block", "budget_us", "seconds", "blocks", "median_us", "p99_us", "max_us", "over_budget", "missed_deadline", "preset", "paint_ms")},
        "search": t["searches"][0], "stages": [[round(at, 3), STATUS[s], k] for at, s, k in t["stages"]],
        "took": [round(v) for v in t["took_us"]], "bin_ms": bin_ms,
        "lanes": [{"group": groups[i], "busy": "".join(str(min(9, max(round(9 * v / bin_ms), int(v > 0.005 * bin_ms)))) for v in busy[i])} for i in keep],
        "row_times": [round(v, 3) for v in rows[:, 0]], "voices": rows[:, 1].astype(int).tolist(),
        "params": [{"name": params[t["params"][k]]["name"], "module": module[t["params"][k]], "values": np.round(rows[:, 2 + k] * 99).astype(int).tolist()} for k in moved],
    }
