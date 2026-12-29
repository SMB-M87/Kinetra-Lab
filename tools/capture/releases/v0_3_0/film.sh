#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
output=$(realpath -m "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$output"
if [[ -n ${3:-} && -x $3/venv/bin/python ]]; then
    export KINETRA_FILM_PYTHON="$(realpath "$3")/venv/bin/python"
    "$KINETRA_FILM_PYTHON" -m pip install --quiet Pillow==11.3.0
fi
cmake --build "$build" --target kinetra_capture --parallel 3
bash "$script/footage.sh" "$build" "$work"
cp "$work"/*.mp4 "$output"
bash "$script/reversi.sh" "$build" "$output"
