#!/usr/bin/env python3
"""synth_v4.json -> Params.gen.h"""
import hashlib
import json
import re
import sys
from pathlib import Path

CURVES = {"linear": "linear", "log": "log", "square": "square", "signed_square": "signedSquare", "integer": "integer"}
UNITS = {"%": "percent", "Hz": "hertz", "ms": "milliseconds", "s": "seconds", "dB": "decibels", "st": "semitones", "ct": "cents"}


def number(x):
    return f"{float(x)!r}f"


def main(source, target):
    schema = json.loads(Path(source).read_text(encoding="utf-8"))
    enums = schema["enums"]
    patch = [(m, p) for m in schema["modules"] for p in m["params"]]
    play = [(schema["play_controls"], p) for p in schema["play_controls"]["params"]]
    rows, seen = [], set()

    for module, p in patch + play:
        pid = p["id"]
        if not re.fullmatch(r"[a-z][a-z0-9_]*", pid) or pid in seen:
            sys.exit(f"{pid}: gecersiz veya tekrarlanan kimlik")
        seen.add(pid)
        if "enum" in p:
            keys = [k for k, _ in enums[p["enum"]]]
            lo, hi, default = 0, len(keys) - 1, keys.index(p["default"])
            curve, unit, choices, n = "choice", "none", f"k{p['enum']}Names", len(keys)
        else:
            lo, hi, default = p["min"], p["max"], p["default"]
            curve, unit, choices, n = CURVES[p["curve"]], UNITS[p["unit"]], "nullptr", 0
        if not lo < hi or not lo <= default <= hi:
            sys.exit(f"{pid}: aralik veya varsayilan hatali")
        if curve == "log" and lo <= 0:
            sys.exit(f"{pid}: log egri icin min > 0 olmali")
        if curve == "signedSquare" and lo != -hi:
            sys.exit(f"{pid}: signed_square simetrik olmali")
        off = "true" if p.get("off_at_min") else "false"
        rows.append(f'    {{ParamId::{pid}, "{pid}", "{p["name"]}", "{module["id"]}", "{module["name"]}", '
                    f"Unit::{unit}, Curve::{curve}, {number(lo)}, {number(hi)}, {number(default)}, {off}, {choices}, {n}}},")

    digest = hashlib.sha256(json.dumps(schema, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
    out = ["// synth_v4.json dosyasindan uretildi, elle degistirme.", "#pragma once", "", "namespace ssv4 {", "",
           f"inline constexpr int kSchemaVersion = {schema['schema_version']};",
           f'inline constexpr const char* kSchemaDigest = "{digest}"; // SHA-256 of the schema as compact, key-sorted JSON',
           f"inline constexpr int kNumPatchParams = {len(patch)};",
           f"inline constexpr int kNumParams = {len(patch) + len(play)};", "",
           "enum class Unit { none, percent, hertz, milliseconds, seconds, decibels, semitones, cents };",
           "enum class Curve { linear, log, square, signedSquare, integer, choice };", ""]
    for name, items in enums.items():
        out.append(f"enum class {name} {{ {', '.join(k for k, _ in items)} }};")
        out.append(f"inline constexpr const char* k{name}Names[] = {{{', '.join(json.dumps(label) for _, label in items)}}};")
    out += ["", "enum class ParamId {"] + [f"    {p['id']}," for _, p in patch + play] + ["};", "",
            "struct ParamInfo {", "    ParamId param;",
            "    const char *id, *name, *module, *moduleName;", "    Unit unit;", "    Curve curve;",
            "    float min, max, def;", "    bool offAtMin;", "    const char* const* choices;", "    int numChoices;", "};", "",
            "inline constexpr ParamInfo kParams[] = {"] + rows + ["};", "", "} // namespace ssv4", ""]

    text = "\n".join(out)
    target = Path(target)
    if not target.exists() or target.read_text(encoding="utf-8") != text:
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:3])
