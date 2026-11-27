#!/usr/bin/env bash
# Regenerates examples/birdsynth/src/impl/BirdReverbCalibration_generated.h from the C++ measurement
# (ReverbCalibrate.cpp). Run from anywhere; paths are resolved relative to this script.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target ReverbCalibrate

"$BUILD_DIR/documentation/BirdSynth/ReverbCalibrate" \
    "$ROOT_DIR/examples/birdsynth/src/impl/BirdReverbCalibration_generated.h"
