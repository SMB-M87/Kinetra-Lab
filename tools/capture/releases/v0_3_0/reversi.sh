#!/usr/bin/env bash
set -euo pipefail
tool=$(realpath "$1")/kinetra_capture
out=$(realpath -m "$2")
shift 2
if [[ ! -x $tool ]]; then
    echo "$tool not found; build it with: cmake --build --preset graphics --target kinetra_capture" >&2
    exit 1
fi
shots=("$@")
((${#shots[@]})) || shots=(turn take-back inside ladder look-back)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
for shot in "${shots[@]}"; do
    scene=reversi-$shot-clip
    "$tool" "$work" "$scene" 2> >(grep -v '^MESA' >&2)
    ffmpeg -y -hide_banner -loglevel error -framerate "$(< "$work/$scene/framerate")" \
        -i "$work/$scene/frame-%04d.png" -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p \
        "$out/reversi-$shot.mp4"
    rm -r "${work:?}/$scene"
    echo "shot reversi-$shot" >&2
done
