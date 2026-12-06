#!/bin/bash
set -eu

export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2
bin=$1
dir=$KINETRA_FILM_WORK
take(){
    local name=$1
    shift
    local fifo="$dir/$name.fifo"
    mkfifo "$fifo"
    ffmpeg -y -hide_banner -loglevel error -f image2pipe -framerate 20 -vcodec pam -i "$fifo" -c:v libx264 -preset ultrafast -crf 13 -threads 2 -pix_fmt yuv420p "$dir/$name.mp4" &
    local encoder=$!
    if ! EVO_SHOT="$name" "$bin" "$@" --record "$fifo" >"$dir/$name.log" 2>&1; then
        kill "$encoder" || true
        cat "$dir/$name.log"
        exit 1
    fi
    wait "$encoder"
    rm "$fifo"
}
take open --open-world --seconds 48 --speed 3
take brain --open-world --brain --seconds 21 --speed 1
take hand --open-world --seconds 14 --speed 1
take rift --school demo --seed 7 --habitat rift --experience --tools --seconds 108 --speed 8
"$bin" --seed 1 --settle --seconds 1650 --save-world "$dir/industrial.world" >"$dir/census.log"
take industry --load-world "$dir/industrial.world" --seconds 70 --speed 4
take camp --open-world --seconds 60 --speed 4
take firehand --open-world --seconds 9 --speed 1
take patches --seed 1 --patches --seconds 104 --speed 8

"$bin" --open-world --seconds 600 --save-world "$dir/continued.world" >"$dir/continuation.log"
take continued --load-world "$dir/continued.world" --seconds 60 --speed 3
