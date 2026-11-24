#!/usr/bin/env bash
# Builds TunedCombExplore, runs it, and renders all four plots via PyConPlot.py.
# Self-contained: sets up its own build dir and Python venv, both gitignored. Run from
# anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target TunedCombExplore

DATA_DIR="$SCRIPT_DIR/generated"
mkdir -p "$DATA_DIR"

"$BUILD_DIR/documentation/Filters/TunedComb/TunedCombExplore" \
    "$DATA_DIR/tc_response.txt" "$DATA_DIR/tc_tuning.txt" "$DATA_DIR/tc_decay.txt" "$DATA_DIR/tc_gain.txt" |
    tee "$DATA_DIR/summary.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tc_response.txt" -o "$SCRIPT_DIR/tc_response.png" \
    --width 1200 --height 600 --cols 1

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tc_tuning.txt" -o "$SCRIPT_DIR/tc_tuning.png" \
    --width 1200 --height 600 --cols 1

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tc_decay.txt" -o "$SCRIPT_DIR/tc_decay.png" \
    --width 1200 --height 700 --cols 1

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tc_gain.txt" -o "$SCRIPT_DIR/tc_gain.png" \
    --width 1200 --height 400 --cols 1

echo "Done: $SCRIPT_DIR/tc_response.png, tc_tuning.png, tc_decay.png, tc_gain.png"
