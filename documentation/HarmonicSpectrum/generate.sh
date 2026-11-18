#!/usr/bin/env bash
# Builds HarmonicSpectrumExplore, runs it, and renders the four plots via PyConPlot.py.
# Self-contained: sets up its own build dir and Python venv, both gitignored. Run from
# anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target HarmonicSpectrumExplore

DATA_DIR="$SCRIPT_DIR/generated"
mkdir -p "$DATA_DIR"

"$BUILD_DIR/documentation/HarmonicSpectrum/HarmonicSpectrumExplore" \
    "$DATA_DIR/hs_scalloping.txt" "$DATA_DIR/hs_saw.txt" "$DATA_DIR/hs_sweep.txt" "$DATA_DIR/hs_decimated.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

PLOT="$ROOT_DIR/documentation/Plot/PyConPlot.py"

python3 "$PLOT" -f "$DATA_DIR/hs_scalloping.txt" -o "$SCRIPT_DIR/hs_scalloping.png" \
    --labelx "offset from the bin (bins)" --labely "dB (top), bins (bottom)" --width 1200 --height 700 --cols 1

python3 "$PLOT" -f "$DATA_DIR/hs_saw.txt" -o "$SCRIPT_DIR/hs_saw.png" \
    --labelx "harmonic" --labely "error (dB)" --width 1200 --height 450 --cols 1

python3 "$PLOT" -f "$DATA_DIR/hs_sweep.txt" -o "$SCRIPT_DIR/hs_sweep.png" \
    --labelx "true ratio to f0" --labely "reported ratio" --width 1200 --height 450 --cols 1

python3 "$PLOT" -f "$DATA_DIR/hs_decimated.txt" -o "$SCRIPT_DIR/hs_decimated.png" \
    --labelx "frequency (Hz)" --labely "dB" --width 1200 --height 700 --cols 1

echo "Done: $SCRIPT_DIR/hs_scalloping.png, hs_saw.png, hs_sweep.png, hs_decimated.png"
