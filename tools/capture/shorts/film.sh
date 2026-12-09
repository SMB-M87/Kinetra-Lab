#!/usr/bin/env bash
# Renders vertical shorts for X and YouTube Shorts from source: the directed Evo build films the
# footage, Kokoro speaks the lines, and cut.py edits picture, labels, captions, voice and music.
# See README.md.
#
# Usage: film.sh BUILD-DIRECTORY OUTPUT-DIRECTORY VERSION SHORT...
#   VERSION, such as v0.2.0, names the folder of its shorts (v0_2_0/); SHORT is a number of a
#   shortNN.py there, or "all". Writes NN-slug.mp4 and NN-slug-cover.png per short (captions burned in, no .srt),
#   and the shorts' section of the version's draft release (shorts-release.md), into
#   OUTPUT-DIRECTORY.
#   KINETRA_FILM_VOICE: the voice of setup_voice.sh (default .docs/voice in the repository).
#   KINETRA_FILM_WORK, when set, keeps the footage, measurements and voice between runs.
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

# The director of the v0.2.0 video, and the shorts' additions, on Evo for this build only.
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
