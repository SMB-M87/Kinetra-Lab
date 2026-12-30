#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repository=$(cd "$here/../../../../.." && pwd)
work=$(realpath -m "$1")
voice=$(realpath "$2")
tree=${3:-$work/tree}
python=$voice/venv/bin/python
export PROOF_WORK=$work PROOF_VOICE=$voice
mkdir -p "$work"/{full,grid,w,out}

if [[ ! -d $tree ]]; then
    git -C "$repository" worktree add --detach "$tree" HEAD
    git -C "$tree" submodule update --init --recursive
    git -C "$tree" apply "$here/proof.patch"
fi
if [[ ! -d $tree/build-graphics ]]; then
    (cd "$tree" && cmake --preset graphics)
fi
cmake --build "$tree/build-graphics" --target kinetra_capture --parallel 3
capture=$tree/build-graphics/kinetra_capture

take() {
    local folder=$1 shot=$2 width=$3 side=$4 to=$work/$1/$2
    [[ -d $to/ok ]] && return
    rm -rf "$to"
    mkdir -p "$to"
    PROOF_SHOT=$shot PROOF_W=$width PROOF_SIDE=$side "$capture" "$to" film-proof-clip > "$to.log" 2>&1
    mv "$to/film-proof-clip" "$to/ok"
}
for shot in five rewind one two three four six try47 try192 try11 try84; do
    take full "$shot" 1920 1
done
for try in 8 11 14 15 18 20 47 49 53 54 59 61 68 74 83 84 86 87 91 97 100 108 110 112 113 128 165 167 168 169 170 172 192; do
    case $try in
        68 | 91 | 87 | 97 | 100 | 128 | 165) take grid "try$try" 480 -1 ;;
        *) take grid "try$try" 480 1 ;;
    esac
done
for scene in dotio-clip i4sim-clip; do
    [[ -d $work/w/$scene ]] || "$capture" "$work/w" "$scene" > "$work/w/$scene.log" 2>&1
done
if [[ ! -d $work/w/rev ]]; then
    "$capture" "$work/w" reversi-inside-clip > "$work/w/reversi.log" 2>&1
    mkdir "$work/w/rev"
    ffmpeg -y -loglevel error -framerate 30 -start_number 151 -i "$work/w/reversi-inside-clip/frame-%04d.png" \
        -frames:v 26 "$work/w/rev/%04d.png"
fi

"$python" "$here/say.py"
rm -f "$work"/out/*.jpg
"$python" "$here/cut.py"
"$python" "$here/sound.py"
ffmpeg -y -loglevel error -framerate 30 -i "$work/out/%04d.jpg" -i "$work/mix.wav" \
    -af "loudnorm=I=-14:TP=-1.2:LRA=9,aresample=48000" -c:v libx264 -crf 20 -preset fast -pix_fmt yuv420p \
    -c:a aac -b:a 256k -shortest -movflags +faststart "$work/proof.mp4"
