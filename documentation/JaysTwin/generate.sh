#!/usr/bin/env bash
# Builds TremoloExplore, traces the reference silhouette and renders the comparison plot. The figure and its
# silhouette are not in git: see README.md. Self-contained: own build dir and Python venv, both gitignored.
# Run from anywhere; every path below is resolved relative to this script's own location.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
ORIGINAL="$SCRIPT_DIR/reference/twinreverb_tremolo_reference.png"
SILHOUETTE="$SCRIPT_DIR/reference/twinreverb_tremolo_cleaned.png"
DATA_DIR="$SCRIPT_DIR/generated"

for file in "$ORIGINAL" "$SILHOUETTE"; do
    [ -f "$file" ] || { echo "missing $file, see README.md" >&2; exit 1; }
done

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target TremoloExplore

mkdir -p "$DATA_DIR"
python3 "$SCRIPT_DIR/extract_reference.py" "$ORIGINAL" "$SILHOUETTE" "$DATA_DIR"
"$BUILD_DIR/documentation/JaysTwin/TremoloExplore" "$DATA_DIR" | tee "$DATA_DIR/summary.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

overlay() {
    printf '@New plot: title="%s" labely="%s" miny=%s maxy=%s\n' "$1" "$3" "$4" "$5"
    cat "$DATA_DIR/tm_ref_$2.txt" "$DATA_DIR/tm_model_$2.txt"
}

{
    overlay "Slow speed (3.75 Hz)" slow_lin "gain" 0 1.1
    overlay "Slow speed (3.75 Hz), in dB" slow_db "gain (dB)" -40 3
    overlay "Fast speed (11.68 Hz)" fast_lin "gain" 0 1.1
    overlay "Fast speed (11.68 Hz), in dB" fast_db "gain (dB)" -40 3
} > "$DATA_DIR/tm_compare.txt"

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tm_compare.txt" -o "$SCRIPT_DIR/tm_compare.png" \
    --width 1400 --height 450 --cols 2 --labelx "time from the first falling edge (s)" --grid

{
    printf '@New plot: title="Slow speed (3.75 Hz): organic variation" labely="gain (dB)" miny=-40 maxy=3\n'
    cat "$DATA_DIR/tm_organic_slow.txt"
    printf '@New plot: title="Fast speed (11.68 Hz): organic variation" labely="gain (dB)" miny=-40 maxy=3\n'
    cat "$DATA_DIR/tm_organic_fast.txt"
} > "$DATA_DIR/tm_organic.txt"

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/tm_organic.txt" -o "$SCRIPT_DIR/tm_organic.png" \
    --width 1400 --height 450 --cols 1 --labelx "time (s)" --grid

echo "Done: $SCRIPT_DIR/tm_compare.png $SCRIPT_DIR/tm_organic.png"
