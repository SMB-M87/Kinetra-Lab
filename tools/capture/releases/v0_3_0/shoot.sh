#!/bin/bash
# Records the footage of the v0.3.0 video with the directed Evo build (../v0_2_0/director.patch,
# applied by footage.sh): every shot is 1920x1080 at 30 frames per second, with a JSON line per
# frame of where its subject is on screen. Usage: shoot.sh KINETRA_EVO [SHOT...]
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
world() { # name seconds evo-args...
    local name=$1 seconds=$2
    shift 2
    [[ -f $dir/$name.world ]] || "$bin" "$@" --seconds "$seconds" --save-world "$dir/$name.world" > "$dir/$name.census" 2>&1
}
world stream 92 --seed 7 --movement body

# Bodies (#652): a group streams past a rock in slow motion, a quarter of real time, so the
# drawing between ticks, the gait, the lean into the turn and the swing of a tail show.
take stream "follow=point at=0.07,-14.32 zoom=0:72,360:56 speed=0:0.25 smooth=2 frames=480" --load-world "$dir/stream.world" --seconds 20 --speed 1

# Energy flows (#653): the release's world under --ecology flow from the start of its ninth minute, the
# morning of its third day, with the statistics on. A hunter is followed at four times real time through
# the minute, slowing to real time as the flows panel turns over at 540 s and shows it whole: light
# taken, plants, grazers and hunters, with the litter, soil and heat beside them.
world energy 480 --graduates --habitat open --settle --hunters demo --ecology flow --seed 1
take energy "follow=hunter zoom=0:40 speed=0:4,420:4,450:1 smooth=2 stats=1 frames=600" --load-world "$dir/energy.world" --seconds 90 --speed 1
