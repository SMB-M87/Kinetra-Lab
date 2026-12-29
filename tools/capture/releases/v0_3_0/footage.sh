#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
export KINETRA_FILM_WORK=$(realpath -m "$2")
shift 2
repo=$(git -C "$script" rev-parse --show-toplevel)
patches=("$script/../v0_2_0/director.patch" "$script/camera.patch")
python=${KINETRA_FILM_PYTHON:-python3}
wanted=" $* "
asked() { [[ $wanted == "  " || $wanted == *" $1 "* ]]; }
shots=" fifty catch $(sed -n 's/^take \([^ ]*\) .*/\1/p' "$script/shoot.sh" | tr '\n' ' ')"
for shot in "$@"; do
    if [[ $shots != *" $shot "* ]]; then
        echo "footage: no shot is called $shot; the shots are:$shots" >&2
        exit 1
    fi
done
mkdir -p "$KINETRA_FILM_WORK"
if asked fifty; then
    if ! "$python" -c "import PIL" 2> /dev/null; then
        echo "footage: $python has no Pillow, which draws the shot fifty; install it, or name one that has it in KINETRA_FILM_PYTHON" >&2
        exit 1
    fi
    if ! "$python" -B -c "import sys; sys.path.insert(0, sys.argv[1]); import fifty; fifty.ImageFont.truetype(fifty.FONT)" \
        "$script" 2> /dev/null; then
        echo "footage: the Inter font, which writes the numbers in the shot fifty, does not load; install fonts-inter (its path is FONT in $script/fifty.py)" >&2
        exit 1
    fi
fi
cmake --build "$build" --target kinetra_evo kinetra_capture --parallel 3
if ! ctest --test-dir "$build" -L release-shot --no-tests=error --output-on-failure; then
    echo "A release-shot check failed: the scene no longer shows what its shot needs." >&2
    echo "Pick the scene again (its world, camera and take lines in shoot.sh; the filming page, Change it) before filming." >&2
    exit 1
fi
if asked fifty; then
    rm -f "$KINETRA_FILM_WORK/fifty.mp4"
    "$python" -B "$script/fifty.py" "$KINETRA_FILM_WORK/fifty.mp4.part"
    mv "$KINETRA_FILM_WORK/fifty.mp4.part" "$KINETRA_FILM_WORK/fifty.mp4"
    echo "shot fifty" >&2
fi
if asked catch; then
    rm -f "$KINETRA_FILM_WORK/catch.mp4"
    pictures=$(mktemp -d)
    "$build/kinetra_capture" "$pictures" evo-catch-clip 2> >(grep -v '^MESA' >&2)
    ffmpeg -y -hide_banner -loglevel error -framerate "$(< "$pictures/evo-catch-clip/framerate")" \
        -i "$pictures/evo-catch-clip/frame-%04d.png" -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p \
        -f mp4 "$KINETRA_FILM_WORK/catch.mp4.part"
    mv "$KINETRA_FILM_WORK/catch.mp4.part" "$KINETRA_FILM_WORK/catch.mp4"
    rm -r "$pictures"
    echo "shot catch" >&2
fi
for shot in "$@"; do
    [[ $shot == fifty || $shot == catch ]] || takes=yes
done
(($#)) && [[ -z ${takes:-} ]] && exit 0
undo() {
    git -C "$repo" apply -R "${patches[1]}"
    git -C "$repo" apply -R "${patches[0]}"
    cmake --build "$build" --target kinetra_evo --parallel 3 > /dev/null || true
}
git -C "$repo" apply "${patches[0]}"
git -C "$repo" apply "${patches[1]}" || { git -C "$repo" apply -R "${patches[0]}"; exit 1; }
trap undo EXIT
cmake --build "$build" --target kinetra_evo --parallel 3
cd "$repo"
bash "$script/shoot.sh" "$build/kinetra_evo" "$@"
