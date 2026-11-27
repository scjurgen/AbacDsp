#!/usr/bin/env bash
# Builds SyrinxExplore, runs it and renders the syrinx charts (PyConPlot.py, plot_spectrogram.py) and
# the comparison with the Python reference (compare_waveforms.py), then the tract, sources and engine
# charts and the preset renders and report (BirdRenderCli, render_presets.py, compare_presets.py).
# Uses the python-reference venv; data and WAVs go to generated/ (gitignored). Run from anywhere.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
DATA_DIR="$SCRIPT_DIR/generated"
VENV="$SCRIPT_DIR/python-reference/.venv"
PLOT="$ROOT_DIR/documentation/Plot/PyConPlot.py"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target SyrinxExplore

mkdir -p "$DATA_DIR"
"$BUILD_DIR/documentation/BirdSynth/SyrinxExplore" "$DATA_DIR"

if [ ! -x "$VENV/bin/python" ]; then
    "$SCRIPT_DIR/python-reference/scripts/setup-venv.sh"
fi
PY="$VENV/bin/python"

"$PY" "$PLOT" -f "$DATA_DIR/syrinx_bifurcation.txt" -o "$SCRIPT_DIR/syrinx_bifurcation.png" \
    --labelx "effort" --labely "amplitude (top), cycles per tau (bottom)" --width 1400 --height 900 --cols 1

"$PY" "$PLOT" -f "$DATA_DIR/syrinx_pitch.txt" -o "$SCRIPT_DIR/syrinx_pitch.png" \
    --labelx "requested f0 (Hz)" --labely "error (cents)" --width 1400 --height 900 --cols 1

"$PY" "$SCRIPT_DIR/plot_spectrogram.py" "$SCRIPT_DIR/syrinx_glide.png" 96000 \
    "$DATA_DIR/syrinx_glide_t0.1.wav" "glide 300 Hz to 12 kHz, tonality 0.1 (saddle-node side), 192 kHz" \
    "$DATA_DIR/syrinx_glide_t0.9.wav" "glide 300 Hz to 12 kHz, tonality 0.9 (Hopf side), 192 kHz"

"$PY" "$SCRIPT_DIR/plot_spectrogram.py" "$SCRIPT_DIR/syrinx_effort.png" 12000 \
    "$DATA_DIR/syrinx_effort_ramp.wav" "effort 0 to 1.5 at 1 kHz, tonality 0.3"

"$PY" "$SCRIPT_DIR/compare_waveforms.py" "$DATA_DIR" "$SCRIPT_DIR/syrinx_python_compare.png"

cmake --build "$BUILD_DIR" --target TractExplore
"$BUILD_DIR/documentation/BirdSynth/TractExplore" "$DATA_DIR"
"$PY" "$SCRIPT_DIR/compare_tract.py" "$DATA_DIR" "$SCRIPT_DIR/tract_compare.png"

cmake --build "$BUILD_DIR" --target SourcesExplore
"$BUILD_DIR/documentation/BirdSynth/SourcesExplore" "$DATA_DIR"
"$PY" "$SCRIPT_DIR/compare_sources.py" "$DATA_DIR" "$SCRIPT_DIR/sources_waveforms.png" \
    "$SCRIPT_DIR/sources_spectra.png"

cmake --build "$BUILD_DIR" --target EngineExplore
"$PY" "$SCRIPT_DIR/compare_engine.py" export "$DATA_DIR"
"$BUILD_DIR/documentation/BirdSynth/EngineExplore" "$DATA_DIR/engine_crow_events.txt" "$DATA_DIR"
"$PY" "$SCRIPT_DIR/compare_engine.py" compare "$DATA_DIR" "$SCRIPT_DIR/engine_crow.png"

if [ ! -f "$ROOT_DIR/build-tests/CMakeCache.txt" ]; then
    "$ROOT_DIR/dev-scripts/dev-configure.sh"
fi
"$ROOT_DIR/dev-scripts/dev-build.sh" BirdRenderCli
"$PY" "$SCRIPT_DIR/render_presets.py"
"$PY" "$SCRIPT_DIR/compare_presets.py"
