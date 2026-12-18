#!/usr/bin/env bash
# Window size sweep of Spectral/PhaseVocoderPitcher.h: builds one PhaseVocoderPitcherWindowSweep per window size
# against a copy of the header with WindowSize replaced (the library file is not touched), runs them and renders
# pvp_window.png. Needs generate.sh to have run once (build dir, venv).
set -euo pipefail

SCRIPT_DIR="$(dirname "$(realpath "${BASH_SOURCE[0]}")")"
ROOT_DIR="$(realpath "$SCRIPT_DIR/../..")"
BUILD_DIR="$ROOT_DIR/build"
SWEEP_DIR="$BUILD_DIR/pvp_window"
DATA_DIR="$SCRIPT_DIR/generated"
WINDOWS=(512 1024 2048 4096)

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DEXPLORE_STUFF=ON -DCMAKE_BUILD_TYPE=Release -DPACKAGE_TESTS=OFF
cmake --build "$BUILD_DIR" --target pitchshifter_pffft

mkdir -p "$SWEEP_DIR/Spectral" "$DATA_DIR"
sed 's/static constexpr size_t WindowSize = 4096;/static constexpr size_t WindowSize = PVP_WINDOW;/' \
    "$ROOT_DIR/src/includes/Spectral/PhaseVocoderPitcher.h" > "$SWEEP_DIR/Spectral/PhaseVocoderPitcher.h"
grep -q "WindowSize = PVP_WINDOW" "$SWEEP_DIR/Spectral/PhaseVocoderPitcher.h"

: > "$DATA_DIR/pvp_window.log"
for window in "${WINDOWS[@]}"; do
    clang++ -std=c++20 -O3 -DNDEBUG -DPVP_WINDOW="$window" \
        -DPFFFT_ENABLE_FLOAT -DPFFFT_ENABLE_DOUBLE $(uname -m | grep -q arm64 && echo -DPFFFT_ENABLE_NEON || echo -DPFFFT_ENABLE_SSE) \
        -I"$SWEEP_DIR" -I"$SCRIPT_DIR" -I"$ROOT_DIR/src/includes" -I"$ROOT_DIR/3rdparty/AudioFile" \
        -isystem "$ROOT_DIR/3rdparty/pffft" \
        "$SCRIPT_DIR/PhaseVocoderPitcherWindowSweep.cpp" "$SCRIPT_DIR/LibraryPitcher.cpp" \
        "$BUILD_DIR/documentation/PitchShifter/libpitchshifter_pffft.a" -o "$SWEEP_DIR/sweep_$window"
    "$SWEEP_DIR/sweep_$window" "$DATA_DIR" | tee -a "$DATA_DIR/pvp_window.log"
done

{
    echo '@New plot: title="Harmonic SNR of a saw shifted +7 against its fundamental, by window size (dB)"'
    for window in "${WINDOWS[@]}"; do cat "$DATA_DIR/pvp_window_p7_$window.txt"; done
    echo
    echo '@New plot: title="Harmonic SNR of a saw shifted -5 against its fundamental, by window size (dB)"'
    for window in "${WINDOWS[@]}"; do cat "$DATA_DIR/pvp_window_m5_$window.txt"; done
} > "$DATA_DIR/pvp_window.txt"

if [ ! -d "$SCRIPT_DIR/.venv" ]; then
    python3 -m venv "$SCRIPT_DIR/.venv"
fi
source "$SCRIPT_DIR/.venv/bin/activate"
pip install --quiet --upgrade pip
pip install --quiet -r "$SCRIPT_DIR/requirements.txt"

python3 "$ROOT_DIR/documentation/Plot/PyConPlot.py" -f "$DATA_DIR/pvp_window.txt" -o "$SCRIPT_DIR/pvp_window.png" \
    --labelx "fundamental (Hz)" --labely "harmonic SNR (dB)" --width 1200 --height 900 --cols 1
