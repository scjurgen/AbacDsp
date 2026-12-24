#!/usr/bin/env bash
# Builds OfflineSpectrogramExplore, runs it, and renders the four plots via PyConPlot.py.
# Self-contained: sets up its own build dir and Python venv, both gitignored. Run from
# anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(realpath "$(dirname "${BASH_SOURCE[0]}")")"
ROOT_DIR="$(realpath "$SCRIPT_DIR/../..")"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target OfflineSpectrogramExplore

DATA_DIR="$SCRIPT_DIR/generated"
mkdir -p "$DATA_DIR"

"$BUILD_DIR/documentation/OfflineSpectrogram/OfflineSpectrogramExplore" \
    "$DATA_DIR/os_scalloping.txt" "$DATA_DIR/os_click.txt" "$DATA_DIR/os_scales.txt" "$DATA_DIR/os_waveform.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

PLOT="$ROOT_DIR/documentation/Plot/PyConPlot.py"

render() {
    python3 "$PLOT" -f "$DATA_DIR/$1.txt" -o "$SCRIPT_DIR/$1.png" \
        --labelx "$2" --labely "$3" --width 1200 --height 500 --cols 1
}

render os_scalloping "offset from bin 40 (bins)" "level (dB)"
render os_click "shift of the click (samples)" "level (dB)"
render os_scales "frequency (Hz)" "position"
render os_waveform "time (s)" "amplitude"

echo "Done: $SCRIPT_DIR/os_scalloping.png, os_click.png, os_scales.png, os_waveform.png"
