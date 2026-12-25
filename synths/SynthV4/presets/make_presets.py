"""presets/factory.json -> Presets.gen.h. Bilinmeyen parametre, aralik disi deger veya tekrar eden isim derlemeyi durdurur."""
import json, sys
from pathlib import Path


def main(schema_path, presets_path, target):
    schema = json.loads(Path(schema_path).read_text(encoding="utf-8"))
    params = {p["id"]: p for m in schema["modules"] for p in m["params"]}
    presets = json.loads(Path(presets_path).read_text(encoding="utf-8"))
    names, rows, lists = set(), [], []
    for i, preset in enumerate(presets):
        name = preset["name"]
        if name in names:
            sys.exit(f"{name}: isim iki kez var")
        names.add(name)
        values = []
        for pid, value in preset["params"].items():
            if pid not in params:
                sys.exit(f"{name}: {pid} yok")
            p = params[pid]
            if "enum" in p:
                keys = [k for k, _ in schema["enums"][p["enum"]]]
                if value not in keys:
                    sys.exit(f"{name}: {pid} icin {value} yok")
                value = keys.index(value)
            elif not p["min"] <= value <= p["max"]:
                sys.exit(f"{name}: {pid} = {value} aralik disinda")
            values.append(f"{{ParamId::{pid}, {float(value)!r}f}}")
        lists.append(f"inline constexpr PresetValue kPreset{i}[] = {{{', '.join(values)}}};")
        rows.append(f'    {{{json.dumps(name)}, "{preset["category"]}", {preset["note"]}, kPreset{i}, {len(values)}}},')
    text = "\n".join(["// factory.json dosyasindan uretildi, elle degistirme.", "#pragma once", '#include "Params.gen.h"', "", "namespace ssv4 {", "",
                      "struct PresetValue { ParamId id; float value; };",
                      "// Parameters that are not listed keep their schema default. `note` is a good key to try the sound on.",
                      "struct FactoryPreset { const char *name, *category; int note; const PresetValue* values; int numValues; };", ""]
                     + lists + ["", "inline constexpr FactoryPreset kFactoryPresets[] = {"] + rows
                     + ["};", f"inline constexpr int kNumFactoryPresets = {len(presets)};", "", "} // namespace ssv4", ""])
    target = Path(target)
    if not target.exists() or target.read_text(encoding="utf-8") != text:
        target.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:4])
