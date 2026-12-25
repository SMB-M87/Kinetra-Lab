#!/bin/bash
set -eu
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=${LP_NUM_THREADS:-3}
bin=$1
shift
dir=$KINETRA_FILM_WORK
wanted=" $* "
take() {
    local name=$1 spec=$2
    shift 2
    [[ $wanted == "  " || $wanted == *" $name "* ]] || return 0
    local fifo="$dir/$name.fifo"
    rm -f "$fifo"
    mkfifo "$fifo"
    ffmpeg -y -hide_banner -loglevel error -f image2pipe -framerate 30 -vcodec pam -i "$fifo" \
        -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p "$dir/$name.mp4" &
    local encoder=$!
    if ! EVO_FILM="fps=30 $spec track=$dir/$name.jsonl" "$bin" "$@" --record "$fifo" > "$dir/$name.log" 2>&1; then
        kill "$encoder" || true
        cat "$dir/$name.log"
        exit 1
    fi
    wait "$encoder"
    rm "$fifo"
    echo "shot $name" >&2
}
world() {
    local name=$1 seconds=$2
    shift 2
    [[ -f $dir/$name.world ]] || "$bin" "$@" --seconds "$seconds" --save-world "$dir/$name.world" > "$dir/$name.census" 2>&1
}
world stream 91 --seed 29 --movement body

take stream "follow=point at=-8.39,-2.98 zoom=0:72,360:56 speed=0:0.25 smooth=2 frames=480" --load-world "$dir/stream.world" --seconds 20 --speed 1

world energy 480 --graduates --habitat open --settle --hunters demo --ecology flow --seed 1
take energy "follow=hunter zoom=0:40 speed=0:4,420:4,450:1 smooth=2 stats=1 debug=1 frames=600" --load-world "$dir/energy.world" --seconds 90 --speed 1
