#!/usr/bin/env bash
# Regenerates src/includes/Generators/SyrinxCalibration_generated.h from the C++ measurement
# (SyrinxCalibrate.cpp) and cross-checks the table against the Python reference table.
# Run from anywhere; paths are resolved relative to this script.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
DATA_DIR="$SCRIPT_DIR/generated"
VENV="$SCRIPT_DIR/python-reference/.venv"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target SyrinxCalibrate

mkdir -p "$DATA_DIR"
"$BUILD_DIR/documentation/BirdSynth/SyrinxCalibrate" \
    "$ROOT_DIR/src/includes/Generators/SyrinxCalibration_generated.h" "$DATA_DIR/syrinx_calibration_cpp.json"

if [ ! -x "$VENV/bin/python" ]; then
    "$SCRIPT_DIR/python-reference/scripts/setup-venv.sh"
fi
"$VENV/bin/python" "$SCRIPT_DIR/compare_calibration.py" "$DATA_DIR/syrinx_calibration_cpp.json" \
    "$SCRIPT_DIR/python-reference/src/birdsynth/sources/syrinx_calibration.json"
