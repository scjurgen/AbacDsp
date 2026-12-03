#!/usr/bin/env bash
# Builds SpringExplore, runs it, and renders the plots: line charts via PyConPlot.py, spectrograms via
# Wavetables/spectrogram_plot.py. Self-contained: sets up its own build dir and Python venv, both gitignored.
# Run from anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target SpringExplore

DATA_DIR="$SCRIPT_DIR/generated"
mkdir -p "$DATA_DIR"

"$BUILD_DIR/documentation/Reverbs/Spring/SpringExplore" "$DATA_DIR" | tee "$DATA_DIR/summary.txt"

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

spectrograms() {
    local out="$1"
    local maxfreq="$2"
    shift 2
    python3 "$ROOT_DIR/documentation/Wavetables/spectrogram_plot.py" -o "$SCRIPT_DIR/$out.png" --width 12 \
        --height 2.6 --mindb -80 --maxdb 0 --maxfreq "$maxfreq" "$@"
    # the magma map has 256 colours: a palette PNG is a third of the size and looks the same
    python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').quantize(256).save(sys.argv[1], optimize=True)" \
        "$SCRIPT_DIR/$out.png"
}

plot sp_group_delay 1200 450 1
plot sp_autocorrelation 1200 500 1
plot sp_contrast 1200 500 1

spectrograms sp_ir_dense 6000 \
    --panel "$DATA_DIR/sp_ir_eigenghost.grid" "Eigenghost's tank: diffuser, 16 lines, Walsh-Hadamard" \
    --panel "$DATA_DIR/sp_ir_chain_before.grid" "Spectral delay filter in front of the 16-line tank" \
    --panel "$DATA_DIR/sp_ir_chain_in_lines.grid" "Spectral delay filter in every line of the 16-line tank"
spectrograms sp_ir_springs 6000 \
    --panel "$DATA_DIR/sp_ir_one_spring.grid" "One spring: one loop, one spectral delay filter" \
    --panel "$DATA_DIR/sp_ir_two_springs.grid" "Two springs, near-identity rotation (0.1 rad)" \
    --panel "$DATA_DIR/sp_ir_four_hadamard.grid" "Four springs, full Walsh-Hadamard"
spectrograms sp_pluck 6000 \
    --panel "$DATA_DIR/sp_pluck_dry.grid" "Plucked A2, dry" \
    --panel "$DATA_DIR/sp_pluck_eigenghost.grid" "Plucked A2 through Eigenghost's tank" \
    --panel "$DATA_DIR/sp_pluck_two_springs.grid" "Plucked A2 through two springs"
spectrograms sp_tank 12000 \
    --panel "$DATA_DIR/sp_tank_one.grid" "SpringReverb: one spring, wide-band series at -30 dB" \
    --panel "$DATA_DIR/sp_tank_two.grid" "SpringReverb: two springs, coupling 0.1 rad" \
    --panel "$DATA_DIR/sp_tank_two_damped.grid" "SpringReverb: two springs, T60 at fC halved (ratio 0.5)"
plot sp_tank_decay 1200 500 1

echo "Done: $SCRIPT_DIR/sp_*.png"
