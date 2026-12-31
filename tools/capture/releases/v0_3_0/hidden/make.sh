#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
releases=$(cd "$here/../.." && pwd)
repository=$(git -C "$here" rev-parse --show-toplevel)
if (($# != 2)); then
    echo "make: usage: make.sh WORK_FOLDER VOICE_FOLDER (the folder that tools/capture/setup_voice.sh filled)" >&2
    exit 1
fi
work=$(realpath -m "$1")
models=$(realpath -m "$2")
python=$models/venv/bin/python
for file in "$python" "$models/kokoro-v1.0.onnx" "$models/voices-v1.0.bin" \
    /usr/share/fonts/opentype/inter/InterDisplay-Black.otf; do
    if [[ ! -e $file ]]; then
        echo "make: $file not found; run tools/capture/setup_voice.sh and install fonts-inter" >&2
        exit 1
    fi
done
mkdir -p "$work"
export HIDDEN_WORK=$work PYTHONPATH=$releases/v0_3_0
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1
tree=$work/tree
mix=$work/mix.wav

prepare_tree() {
    [[ -d $tree ]] && return
    git -C "$repository" worktree add --detach "$tree" HEAD
    git -C "$tree" submodule update --init --recursive
    git -C "$tree" apply "$releases/v0_2_0/director.patch"
    git -C "$tree" apply "$releases/v0_3_0/camera.patch"
    git -C "$tree" apply "$here/skater.patch"
}

build_cameras() {
    [[ -d $tree/build-graphics ]] || (cd "$tree" && cmake --preset graphics)
    cmake --build "$tree/build-graphics" --target kinetra_capture kinetra_evo --parallel 4
}

step() {
    "$python" -B -m "hidden.$1" "${@:2}"
}

loudness() {
    ffmpeg -hide_banner -nostats -i "$mix" -af ebur128 -f null - 2>&1 | awk '/^ *I:/ { found = $2 } END { print found }'
}

join() {
    local gain limit=0.76
    gain=$(awk -v now="$(loudness)" 'BEGIN { print -14 - now }')
    ffmpeg -y -loglevel error -framerate 30 -i "$work/pictures/%05d.jpg" -i "$mix" \
        -af "volume=${gain}dB,aresample=192000,alimiter=limit=$limit:level=false:attack=2:release=60,aresample=48000" \
        -vf "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p" -colorspace bt709 -color_primaries bt709 \
        -color_trc bt709 -color_range tv -c:v libx264 -crf 17 -preset medium -c:a aac -b:a 256k \
        -movflags +faststart "$work/film.mp4"
}

prepare_tree
build_cameras
"$python" -m pip install --quiet --disable-pip-version-check Pillow==11.3.0
step filming "$tree/build-graphics/kinetra_capture" "$tree/build-graphics/kinetra_evo"
step gallery "$(git -C "$repository" remote get-url origin)"
step voice "$models"
step score
rm -rf "$work/pictures"
step picture
join
step captions "$work/film.srt"
echo "$work/film.mp4"
