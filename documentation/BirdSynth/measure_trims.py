#!/usr/bin/env python3
"""Measure the per-bird trim_db that puts every preset's dry peak at TARGET_DBFS.

Renders each preset's base script with BirdRenderCli dry (environment none, distance 0, mono,
which equals the bird before pan) for the score's length, with the score's seed and four
more, and takes the loudest peak. The new trim is the current one (bird_trims.json, the value
json_to_lua.py wrote into the script) plus the distance of that peak to the target, so a
rerun after regenerating the scripts confirms the target. Writes bird_trims.json; run
json_to_lua.py afterwards. crow-bouts.lua (hand-written) takes the crow-caw value by hand.

Usage: measure_trims.py [--cli PATH] [name ...]
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE / "python-reference/src"))

from birdsynth import compose, wavio  # noqa: E402

PRESETS = HERE / "python-reference/src/birdsynth/presets"
SCRIPTS = ROOT / "examples/birdsynth/base-scripts"
CLI = ROOT / "build-tests/examples/birdsynth/src/unittests/BirdRenderCli"
TRIMS = HERE / "bird_trims.json"
OUT = HERE / "generated/trims"
SAMPLE_RATE = 48000
TARGET_DBFS = -6.0
EXTRA_SEEDS = (101, 102, 103, 104)


def load_trims():
    return json.loads(TRIMS.read_text()) if TRIMS.exists() else {}


def dry_peak_dbfs(cli, name, seconds, seed):
    wav = OUT / f"{name}-seed{seed}.wav"
    command = [
        str(cli),
        str(SCRIPTS / f"{name}.lua"),
        f"{seconds:.4f}",
        str(wav),
        "--seed",
        str(seed),
    ]
    command += ["--environment", "none", "--distance", "0", "--channels", "1"]
    run = subprocess.run(command, capture_output=True, text=True, check=False)
    if run.returncode != 0:
        raise RuntimeError(f"{name} seed {seed}: {run.stderr.strip()}")
    data, _ = wavio.read(wav)
    return 20.0 * np.log10(max(float(np.max(np.abs(data))), 1e-12))


def measure(cli, name, current):
    score = json.loads((PRESETS / f"{name}.json").read_text())
    seconds = compose.render(score, sample_rate=SAMPLE_RATE).duration
    seeds = (max(1, score.get("seed", 1)), *EXTRA_SEEDS)
    peaks = [dry_peak_dbfs(cli, name, seconds, seed) for seed in seeds]
    trim = round(current + TARGET_DBFS - max(peaks), 1)
    spread = max(peaks) - min(peaks)
    peak = f"peak {max(peaks):6.1f} dBFS (seed spread {spread:4.1f} dB)"
    print(f"{name:22s} {peak}, trim {current:5.1f} -> {trim:5.1f}")
    return trim


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cli", type=Path, default=CLI)
    parser.add_argument("names", nargs="*", help="preset names (default: all)")
    args = parser.parse_args()
    names = args.names or sorted(p.stem for p in PRESETS.glob("*.json"))
    OUT.mkdir(parents=True, exist_ok=True)
    trims = load_trims()
    for name in names:
        trims[name] = measure(args.cli, name, trims.get(name, 0.0))
    TRIMS.write_text(json.dumps(dict(sorted(trims.items())), indent=2) + "\n")
    print(f"wrote {TRIMS}")


if __name__ == "__main__":
    main()
