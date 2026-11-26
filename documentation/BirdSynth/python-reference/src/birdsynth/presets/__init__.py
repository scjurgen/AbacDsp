"""Bundled preset scores (``*.json`` next to this file)."""

import json
from pathlib import Path

PRESET_DIR = Path(__file__).parent

# Order for listing: from tiny to giant, the nightingale last.
ORDER = [
    "tiny-chip",
    "warbler-trill",
    "two-voice-song",
    "dove-coo",
    "owl-hoot",
    "crow-caw",
    "goose-honk-and-hiss",
    "crane-bugle",
    "stork-clatter",
    "giant-3m",
    "nightingale",
]


def preset_names():
    found = {p.stem for p in PRESET_DIR.glob("*.json")}
    return [n for n in ORDER if n in found] + sorted(found - set(ORDER))


def preset_path(name):
    path = PRESET_DIR / f"{name}.json"
    if not path.exists():
        raise KeyError(f"unknown preset '{name}'; available: {', '.join(preset_names())}")
    return path


def load_preset(name):
    return json.loads(preset_path(name).read_text())
