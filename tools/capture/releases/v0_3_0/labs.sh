#!/usr/bin/env bash
set -euo pipefail
build=$(realpath "$1")
out=$(realpath -m "$2")
shift 2
declare -A scenes=([skate]=film-riders-clip [reversi-inside]=reversi-inside-clip [rush]=film-rush-hour-clip
                   [end]=film-end-screen-clip)
shots=("$@")
((${#shots[@]})) || shots=(skate reversi-inside rush end)
for shot in "${shots[@]}"; do
    if [[ -z ${scenes[$shot]:-} ]]; then
        echo "labs: no shot is called $shot; the shots are: skate reversi-inside rush end" >&2
        exit 1
    fi
done
cmake --build "$build" --target kinetra_capture --parallel 3
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
for shot in "${shots[@]}"; do
    scene=${scenes[$shot]}
    rm -f "$out/$shot.mp4"
    "$build/kinetra_capture" "$work" "$scene" 2> >(grep -v '^MESA' >&2)
    ffmpeg -y -hide_banner -loglevel error -framerate "$(< "$work/$scene/framerate")" \
        -i "$work/$scene/frame-%04d.png" -vf scale=1920:1080:flags=lanczos -c:v libx264 -preset veryfast -crf 14 \
        -pix_fmt yuv420p -f mp4 "$out/$shot.mp4.part"
    mv "$out/$shot.mp4.part" "$out/$shot.mp4"
    rm -r "${work:?}/$scene"
    echo "shot $shot" >&2
done
