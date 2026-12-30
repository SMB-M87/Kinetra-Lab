#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
output=$(realpath -m "$2")
export KINETRA_FILM_VOICE=$(realpath -m "${3:?film: name the folder that tools/capture/setup_voice.sh filled}")
export KINETRA_FILM_PYTHON="$KINETRA_FILM_VOICE/venv/bin/python"
for file in "$KINETRA_FILM_PYTHON" "$KINETRA_FILM_VOICE/kokoro-v1.0.onnx" "$KINETRA_FILM_VOICE/voices-v1.0.bin"; do
    if [[ ! -e $file ]]; then
        echo "film: $file not found; set the voice up with tools/capture/setup_voice.sh" >&2
        exit 1
    fi
done
keep=${KINETRA_FILM_WORK:-}
export KINETRA_FILM_WORK=${keep:-$(mktemp -d)}
[[ -n $keep ]] || trap 'rm -rf "$KINETRA_FILM_WORK"' EXIT
export KINETRA_FILM_OUTPUT=$output
mkdir -p "$KINETRA_FILM_WORK" "$output"

read -ra wanted < <("$KINETRA_FILM_PYTHON" -B "$script/script.py")
game=() labs=() drawn=
for take in "${wanted[@]}"; do
    [[ -f $KINETRA_FILM_WORK/$take.mp4 ]] && continue
    case $take in
        skate | reversi-inside | rush | end) labs+=("$take") ;;
        tree) drawn=yes ;;
        *) game+=("$take") ;;
    esac
done
"$KINETRA_FILM_PYTHON" -m pip install --quiet --disable-pip-version-check Pillow==11.3.0
if [[ -n $drawn ]]; then
    "$KINETRA_FILM_PYTHON" -B "$script/tree.py" "$KINETRA_FILM_WORK/tree.mp4.part"
    mv "$KINETRA_FILM_WORK/tree.mp4.part" "$KINETRA_FILM_WORK/tree.mp4"
fi
if ((${#game[@]})); then
    bash "$script/footage.sh" "$build" "$KINETRA_FILM_WORK" "${game[@]}"
fi
if ((${#labs[@]})); then
    bash "$script/labs.sh" "$build" "$KINETRA_FILM_WORK" "${labs[@]}"
fi
"$KINETRA_FILM_PYTHON" -B "$script/cut.py"
