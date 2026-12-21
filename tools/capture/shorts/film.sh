#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$script" rev-parse --show-toplevel)
build=$(realpath "$1")
output=$(realpath -m "$2")
export KINETRA_SHORTS_VERSION=$3
folder="$script/${3//./_}"
shift 3
if [[ ! -f $folder/catalog.py ]]; then
    echo "shorts: $KINETRA_SHORTS_VERSION has no shorts (${folder#"$repo/"}/catalog.py)" >&2
    exit 1
fi
if [[ ${1:-} == all ]]; then
    set -- $(cd "$folder" && ls short[0-9][0-9].py | sed 's/short\(..\)\.py/\1/')
fi
export KINETRA_FILM_VOICE=$(realpath "${KINETRA_FILM_VOICE:-$repo/.docs/voice}")
keep=${KINETRA_FILM_WORK:-}
mkdir -p "$output"
python="$KINETRA_FILM_VOICE/venv/bin/python"
for font in /usr/share/fonts/opentype/inter/InterDisplay-Black.otf \
    /usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Bold.ttf; do
    if [[ ! -f $font ]]; then
        echo "shorts: $font not found; install fonts-inter and fonts-jetbrains-mono" >&2
        exit 1
    fi
done
for short in "$@"; do
    if [[ ! -f $folder/short$short.py ]]; then
        echo "shorts: short $short has no script yet (${folder#"$repo/"}/short$short.py)" >&2
        exit 1
    fi
done
python3 "$script/release.py" "$output/shorts-release.md"

undo() {
    git -C "$repo" apply -R "$script/shorts.patch"
    git -C "$repo" apply -R "$script/../releases/v0_2_0/director.patch"
    cmake --build "$build" --target kinetra_evo --parallel 3 > /dev/null || true
}
git -C "$repo" apply "$script/../releases/v0_2_0/director.patch"
git -C "$repo" apply "$script/shorts.patch"
trap undo EXIT
cmake --build "$build" --target kinetra_evo kinetra_capture --parallel 3
"$python" -m pip install --quiet Pillow==11.3.0

for short in "$@"; do
    export KINETRA_FILM_WORK=${keep:+$keep/$short}
    export KINETRA_FILM_WORK=${KINETRA_FILM_WORK:-$(mktemp -d)}
    mkdir -p "$KINETRA_FILM_WORK"
    python3 "$script/shoot.py" "$build/kinetra_evo" "$short"
    (cd "$script" && "$python" voice.py "$short" && "$python" cut.py "$short" "$output")
    [[ -n $keep ]] || rm -rf "$KINETRA_FILM_WORK"
done
