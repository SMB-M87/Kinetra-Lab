#!/bin/bash
# Records the footage of the v0.2.0 video with the directed Evo build (director.patch): every
# shot is 1920x1080 at 30 frames per second, with a JSON line per frame of where its subject
# and the camps nearby are on screen. Usage: shoot.sh KINETRA_EVO [SHOT...]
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
world industrial 1650 --seed 1 --settle
world early 85 --seed 1 --settle
world continued 600 --open-world

# The cold open: a cart puller at an industrial camp, the camera pulls back to reveal the camp.
take cold "follow=miner zoom=0:78,120:78,420:38 smooth=3 frames=480" --load-world "$dir/industrial.world" --seconds 32 --speed 2
# One grazer, close, then the whole meadow.
take meadow "follow=grazer zoom=0:64,300:64,560:24 smooth=2 frames=900" --seed 3 --hunters demo --seconds 32 --speed 1
# The first fire of seed 1, at 101.3 simulated seconds.
take fire "follow=camp_fire tribe=0 subject=carrier_far subject_at=200 offset=6,1 zoom=0:44,480:60,700:60 smooth=4 frames=760" --load-world "$dir/early.world" --seconds 26 --speed 1
# The clock: the same tribe from its first minutes, sped up from real time to 90 times it.
take clock "follow=none zoom=0:40,190:40,480:27 speed=0:1,190:1,400:90 smooth=2 frames=1230" --load-world "$dir/early.world" --seconds 3000 --speed 1
# A grazer that knows every craft.
take knower "follow=knower zoom=0:62 smooth=3 speed=0:1.5 frames=600" --load-world "$dir/industrial.world" --seconds 30 --speed 1
# The industrial camp: kiln, field, engine, huts and mine.
take industry "follow=camp_industry zoom=0:30,540:44 smooth=4 frames=540" --load-world "$dir/industrial.world" --seconds 54 --speed 3
# The open world at minute ten, and the same world at minute twenty.
take open "follow=camp_fire zoom=0:40,120:40,480:11 smooth=2 frames=660" --open-world --seconds 36 --speed 2
take later "follow=camp_fire zoom=0:11,420:13 smooth=2 frames=570" --load-world "$dir/continued.world" --seconds 40 --speed 2
# The brain inspector: a click selects the creature and locks the camera on it, then it is named.
take brain "follow=carrier zoom=0:40,60:52 smooth=3 select=24 name=54 type=66 frames=960" --open-world --seconds 33 --speed 1
# The hand.
take hand "follow=carrier zoom=0:56 smooth=3 feed=180,300 frames=480" --open-world --seconds 16 --speed 1
# The rift with tools, and food in patches.
take rift "follow=none zoom=0:15 frames=420" --school demo --seed 7 --habitat rift --experience --tools --seconds 112 --speed 8
take patches "follow=none zoom=0:15 frames=360" --seed 1 --patches --seconds 96 --speed 8
