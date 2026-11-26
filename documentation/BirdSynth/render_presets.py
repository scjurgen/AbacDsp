#!/usr/bin/env python3
"""Render every preset with the Python reference and with the C++ port, for listening.

For each preset: generated/presets/<name>-python.wav (birdsynth.compose.render) and
generated/presets/<name>-cpp.wav (BirdRenderCli on base-scripts/<name>.lua, same seed,
environment and length, normalized to the score's normalize_dbfs like the Python render).
Both run at 48 kHz, the plugin's rate, also for presets scored at another rate.
Run with the python-reference venv; BirdRenderCli is built by dev-scripts/dev-build.sh.

Usage: render_presets.py [--cli PATH] [--out DIR] [name ...]
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE / "python-reference/src"))

from birdsynth import compose, wavio  # noqa: E402

PRESETS = HERE / "python-reference/src/birdsynth/presets"
SCRIPTS = ROOT / "examples/birdsynth/base-scripts"
CLI = ROOT / "build-tests/examples/birdsynth/src/unittests/BirdRenderCli"
OUT = HERE / "generated/presets"
SAMPLE_RATE = 48000


def cli_arguments(score):
    env = score.get("environment", {})
    args = ["--seed", str(score.get("seed", 0))]
    args += ["--environment", env.get("reverb", "none")]
    args += ["--distance", str(env.get("distance_m", 0.0))]
    args += ["--mix", str(env.get("mix", 0.25))]
    args += ["--pan", str(env.get("pan", 0.0))]
    args += ["--channels", str(env.get("channels", 1))]
    args += ["--normalize-dbfs", str(score.get("format", {}).get("normalize_dbfs", -1.0))]
    return args


def render(name, cli, out):
    score = json.loads((PRESETS / f"{name}.json").read_text())
    result = compose.render(score, sample_rate=SAMPLE_RATE)
    python_wav = out / f"{name}-python.wav"
    wavio.write(python_wav, result.audio, result.sample_rate, 24)
    cpp_wav = out / f"{name}-cpp.wav"
    script = SCRIPTS / f"{name}.lua"
    command = [str(cli), str(script), f"{result.duration:.4f}", str(cpp_wav), *cli_arguments(score)]
    run = subprocess.run(command, capture_output=True, text=True, check=False)
    status = run.stdout.strip() or run.stderr.strip()
    print(f"{name}: python {result.duration:.2f} s; cpp: {status}")
    return run.returncode == 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cli", type=Path, default=CLI)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("names", nargs="*", help="preset names (default: all)")
    args = parser.parse_args()
    names = args.names or sorted(p.stem for p in PRESETS.glob("*.json"))
    args.out.mkdir(parents=True, exist_ok=True)
    ok = all([render(name, args.cli, args.out) for name in names])
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
