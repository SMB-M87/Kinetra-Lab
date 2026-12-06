#!/usr/bin/env bash
# Produce the changes-only preview from source using the candidate's Evo runtime.
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
output=$(realpath -m "$2")
export KINETRA_FILM_VOICE=$(realpath "$3")
repo=$(git -C "$script" rev-parse --show-toplevel)
mkdir -p "$(dirname "$output")"
export KINETRA_FILM_WORK=$(mktemp -d)
export KINETRA_FILM_OUTPUT="$KINETRA_FILM_WORK/export"
mkdir "$KINETRA_FILM_OUTPUT"
undo() {
    git -C "$repo" apply -R "$script/evo-recording.patch"
    rm -rf "$KINETRA_FILM_WORK"
}
git -C "$repo" apply "$script/evo-recording.patch"
trap undo EXIT
cmake --build "$build" --target kinetra_evo --parallel 3
git -C "$repo" fetch --no-recurse-submodules origin refs/tags/v0.1.0
git -C "$repo" show FETCH_HEAD:docs/media/launcher-evo-habitats.png > "$KINETRA_FILM_WORK/oldmenu.png"
git -C "$repo" show FETCH_HEAD:docs/media/evo-meadow-clip.gif > "$KINETRA_FILM_WORK/baseline.gif"
bash "$script/shoot.sh" "$build/kinetra_evo"
python="$KINETRA_FILM_VOICE/venv/bin/python"
"$python" -m pip install --quiet Pillow==11.3.0
"$python" "$script/speak.py"
"$python" "$script/render.py" {0..16}
"$python" "$script/package.py"
for file in "$KINETRA_FILM_OUTPUT"/kinetra-lab-tour*; do
    suffix=${file##*/kinetra-lab-tour}
    cp "$file" "${output%.mp4}$suffix"
done
