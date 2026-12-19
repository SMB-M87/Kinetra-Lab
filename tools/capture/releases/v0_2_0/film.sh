#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
output=$(realpath -m "$2")
export KINETRA_FILM_VOICE=$(realpath "$3")
repo=$(git -C "$script" rev-parse --show-toplevel)
mkdir -p "$(dirname "$output")"
keep=${KINETRA_FILM_WORK:-}
export KINETRA_FILM_WORK=${keep:-$(mktemp -d)}
export KINETRA_FILM_OUTPUT="$KINETRA_FILM_WORK/export"
mkdir -p "$KINETRA_FILM_OUTPUT"
for font in /usr/share/fonts/opentype/inter/InterDisplay-Black.otf \
    /usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Bold.ttf; do
    if [[ ! -f $font ]]; then
        echo "film: $font not found; install fonts-inter and fonts-jetbrains-mono" >&2
        exit 1
    fi
done

undo() {
    git -C "$repo" apply -R "$script/director.patch"
    cmake --build "$build" --target kinetra_evo --parallel 3 > /dev/null || true
    [[ -n $keep ]] || rm -rf "$KINETRA_FILM_WORK"
}
git -C "$repo" apply "$script/director.patch"
trap undo EXIT
cmake --build "$build" --target kinetra_evo --parallel 3

bash "$script/shoot.sh" "$build/kinetra_evo"
python="$KINETRA_FILM_VOICE/venv/bin/python"
"$python" -m pip install --quiet Pillow==11.3.0
(cd "$script" && "$python" speak.py && "$python" edit.py && "$python" thumbnail.py)
for file in "$KINETRA_FILM_OUTPUT"/kinetra-lab-tour*; do
    suffix=${file##*/kinetra-lab-tour}
    cp "$file" "${output%.mp4}$suffix"
done
