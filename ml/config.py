from pathlib import Path

import torch
import yaml


def load_config(overrides=(), path=Path(__file__).with_name("config.yaml")):
    config = yaml.safe_load(Path(path).read_text(encoding="utf-8"))
    for item in overrides:
        name, sep, value = item.partition("=")
        place, *inner = name.split(".")
        target = config if not inner else config[place]
        key = inner[0] if inner else place
        if not sep or key not in target:
            raise SystemExit(f"bilinmeyen ayar: {item}")
        target[key] = yaml.safe_load(value)
    return config


def pick_device(name=None):
    return torch.device(name or ("cuda" if torch.cuda.is_available() else "mps" if torch.backends.mps.is_available() else "cpu"))
