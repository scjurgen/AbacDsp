#!/usr/bin/env bash
# Create the project-local virtual environment in .venv, install the
# dependencies from requirements.txt and birdsynth itself in editable mode.
#
# Usage:  scripts/setup-venv.sh            (uses python3 from PATH)
#         PYTHON=python3.13 scripts/setup-venv.sh
# Then:   source .venv/bin/activate

set -euo pipefail

ROOT="$(dirname "$(dirname "$(realpath "$0")")")"
PYTHON="${PYTHON:-python3}"
VENV="$ROOT/.venv"

if [ ! -d "$VENV" ]; then
    echo "Creating virtual environment in $VENV"
    "$PYTHON" -m venv "$VENV"
fi

"$VENV/bin/python" -m pip install --upgrade pip
"$VENV/bin/python" -m pip install -r "$ROOT/requirements.txt"
"$VENV/bin/python" -m pip install --no-deps -e "$ROOT"

echo
echo "Done. Activate with:"
echo "    source .venv/bin/activate"
