#!/usr/bin/env bash
# Builds TubeStagesExplore, runs it, and renders the six plots via PyConPlot.py.
# Self-contained: sets up its own build dir and Python venv, both gitignored. Run from
# anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target TubeStagesExplore

DATA_DIR="$SCRIPT_DIR/generated"
mkdir -p "$DATA_DIR"

"$BUILD_DIR/documentation/NonLinear/TubeStages/TubeStagesExplore" \
    "$DATA_DIR/ts_static.txt" "$DATA_DIR/ts_harmonics.txt" "$DATA_DIR/ts_burst.txt" \
    "$DATA_DIR/ts_hysteresis.txt" "$DATA_DIR/ts_aliasing.txt" "$DATA_DIR/ts_separable.txt" |
    tee "$DATA_DIR/summary.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

plot() {
    python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/$1.txt" -o "$SCRIPT_DIR/$1.png" \
        --width "$2" --height "$3" --cols "$4"
}

plot ts_static 1200 900 1
plot ts_harmonics 1200 450 2
plot ts_burst 1200 1100 1
plot ts_hysteresis 1200 450 2
plot ts_aliasing 1200 450 2
plot ts_separable 1200 700 1

echo "Done: $SCRIPT_DIR/ts_*.png"
