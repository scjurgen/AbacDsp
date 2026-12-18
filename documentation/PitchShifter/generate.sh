#!/usr/bin/env bash
# Builds PitchShifterExplore, runs it, renders the plots via PyConPlot.py and writes the listening files to audio/
# (gitignored). Guitar recordings from guitar-samples/ are processed when present.
# Self-contained: sets up its own build dir and Python venv, both gitignored.
set -euo pipefail

SCRIPT_DIR="$(dirname "$(realpath "${BASH_SOURCE[0]}")")"
ROOT_DIR="$(realpath "$SCRIPT_DIR/../..")"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target PitchShifterExplore PhaseVocoderPitcherAnalysis

DATA_DIR="$SCRIPT_DIR/generated"
AUDIO_DIR="$SCRIPT_DIR/audio"
GUITAR=()
for name in "scale C3-C4 from bar 1 and C4-C5 from bar 4-120 BPM.wav" "Guitar various Bends (+-2 semitones).wav"; do
    [ -f "$ROOT_DIR/guitar-samples/$name" ] && GUITAR+=("$ROOT_DIR/guitar-samples/$name")
done

"$BUILD_DIR/documentation/PitchShifter/PitchShifterExplore" "$DATA_DIR" "$AUDIO_DIR" ${GUITAR[@]+"${GUITAR[@]}"}

"$BUILD_DIR/documentation/PitchShifter/PhaseVocoderPitcherAnalysis" "$DATA_DIR" | tee "$DATA_DIR/pvp_timing.log"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

PLOT="$ROOT_DIR/documentation/Plot/PyConPlot.py"

python3 "$PLOT" -f "$DATA_DIR/ps_spectrum_sine.txt" -o "$SCRIPT_DIR/ps_spectrum_sine.png" \
    --labelx "frequency (Hz)" --labely "dB" --width 1200 --height 500 --cols 1
python3 "$PLOT" -f "$DATA_DIR/ps_spectrum_saw.txt" -o "$SCRIPT_DIR/ps_spectrum_saw.png" \
    --labelx "frequency (Hz)" --labely "dB" --width 1400 --height 1000 --cols 1
python3 "$PLOT" -f "$DATA_DIR/ps_spectrum_e2.txt" -o "$SCRIPT_DIR/ps_spectrum_e2.png" \
    --labelx "frequency (Hz)" --labely "dB" --width 1400 --height 1000 --cols 1
python3 "$PLOT" -f "$DATA_DIR/ps_sweep.txt" -o "$SCRIPT_DIR/ps_sweep.png" \
    --labelx "shift (semitones)" --labely "" --width 1400 --height 1000 --cols 2
python3 "$PLOT" -f "$DATA_DIR/ps_resolution.txt" -o "$SCRIPT_DIR/ps_resolution.png" \
    --labelx "fundamental (Hz)" --labely "harmonic SNR (dB)" --width 1200 --height 500 --cols 1

python3 "$PLOT" -f "$DATA_DIR/pvp_shift.txt" -o "$SCRIPT_DIR/pvp_shift.png" \
    --labelx "shift (semitones)" --labely "" --width 1400 --height 1000 --cols 2
python3 "$PLOT" -f "$DATA_DIR/pvp_runtime.txt" -o "$SCRIPT_DIR/pvp_runtime.png" \
    --labelx "time (s)" --labely "harmonic SNR (dB)" --width 1200 --height 450 --cols 1
python3 "$PLOT" -f "$DATA_DIR/pvp_timing.txt" -o "$SCRIPT_DIR/pvp_timing.png" \
    --labelx "block" --labely "us" --width 1200 --height 450 --cols 1

echo "Done: plots in $SCRIPT_DIR, audio in $AUDIO_DIR"
