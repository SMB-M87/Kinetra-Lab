#!/bin/bash
set -eu
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=${LP_NUM_THREADS:-3}
bin=$1
shift
dir=$KINETRA_FILM_WORK
wanted=" $* "
asked() { [[ $wanted == "  " || $wanted == *" $1 "* ]]; }
declare -A cameras
camera() { cameras[$1]=$2; }
take() {
    local name=$1 spec=$2
    shift 2
    asked "$name" || return 0
    local fifo="$dir/$name.fifo"
    rm -f "$fifo" "$dir/$name.mp4"
    mkfifo "$fifo"
    ffmpeg -y -hide_banner -loglevel error -f image2pipe -framerate 30 -vcodec pam -i "$fifo" \
        -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p -f mp4 "$dir/$name.mp4.part" &
    local encoder=$!
    if ! EVO_FILM="fps=30 $spec track=$dir/$name.jsonl" EVO_CAMERA="${cameras[$name]:-}" \
        "$bin" "$@" --record "$fifo" > "$dir/$name.log" 2>&1; then
        kill "$encoder" || true
        cat "$dir/$name.log"
        exit 1
    fi
    wait "$encoder"
    mv "$dir/$name.mp4.part" "$dir/$name.mp4"
    rm "$fifo"
    echo "shot $name" >&2
}
world() {
    local name=$1 seconds=$2
    shift 2
    asked "$name" || return 0
    [[ -f $dir/$name.world ]] || "$bin" "$@" --seconds "$seconds" --save-world "$dir/$name.world" > "$dir/$name.census" 2>&1
}
code() {
    local name=$1 seconds=$2 title=$3
    shift 3
    asked "$name" || return 0
    echo "$title $("$bin" "$@" --seconds "$seconds" --code | tail -1)" > "$dir/$name.evo"
}
line="--graduates --settle --one-founder --habitat regions --seed 50"
another="--graduates --settle --one-founder --habitat regions --seed 1"
real="--seconds 60 --speed 1"

camera founder "free=1158"
take founder "follow=none zoom=0:44 speed=0:1,900:1,901:12,1040:12,1041:1 frames=1290" $line $real

camera night "free=1 go=1050:-18.5:18,1400:-12.1:-14"
take night "follow=point at=-12.1,-14.0 smooth=2 zoom=0:30,1050:30,1150:42,1380:42,1440:30 speed=0:660,10:660,11:1,800:1,830:0.62,1130:0.62,1150:0.5,1320:0.5,1380:1 frames=1650" $line $real

camera walk "take=25:124"
take walk "follow=none zoom=0:34 speed=0:850,10:850,11:1 frames=1300" $line $real

camera village "free=1"
take village "follow=point at=1.1,-4.8 zoom=0:40,200:40,400:26,500:26,640:54 speed=0:1200,10:1200,11:1,30:48,500:48,501:1 frames=800" $line $real

camera backout "free=1 take=510:939,718:942"
take backout "follow=point at=1.1,-4.8 smooth=3 zoom=0:28,70:28,250:4.2,480:4.2,700:200,790:200,900:640,1400:640,1600:200 speed=0:4980,10:4980,11:4,491:4,492:1,716:1,730:0.27 frames=1740" $line $real

camera sixth "free=1 take=11:942"
take sixth "follow=point at=0,0 zoom=0:200,60:200,300:13,700:10 speed=0:5195,10:5195,11:1,560:1,570:3,1015:3,1030:1,1077:1,1090:0.5 frames=1255" $line $real

camera after "free=1 take=11:942"
take after "follow=point at=-10,-5 zoom=0:44,1050:44,1184:10,1420:10,2300:14 speed=0:5370,10:5370,11:1,1054:1,1086:44.5,1416:44.5,1450:0.05,1500:0.05,1510:0.0167,1740:0.0167,1760:0.6 frames=2300" $line $real

camera hand "lab=1 free=1 rules=1 click=12:87:1053,16:171:1053,33:1620:123 take=30:187 close=36 move=120:187:12:-1 go=240:19.8:7.8 flood=330:19.8:7.8"
take hand "follow=point at=7,-2 zoom=0:48 speed=0:1455,10:1455,11:1 frames=600" $line $real

code send 416 Yara $another
take send "follow=camp tribe=4 zoom=0:24 speed=0:1,200:1,260:90 frames=600" --open-world --send "$dir/send.evo" $real

take last "follow=none zoom=0:44 speed=0:0.65 frames=315" $another $real

camera two "take=12:69,130:94"
take two "follow=none zoom=0:60 speed=0:940,10:940,11:1 frames=420" $line --bonds $real

world stream 234 --seed 145 --movement body
take stream "follow=point at=-10.11,2.34 zoom=0:72,360:56 speed=0:0.25 smooth=2 frames=480" --load-world "$dir/stream.world" --seconds 20 --speed 1

world energy 480 --graduates --habitat open --settle --hunters demo --ecology flow --seed 25
take energy "follow=hunter zoom=0:40 speed=0:4,420:4,450:1 smooth=2 stats=1 debug=1 frames=600" --load-world "$dir/energy.world" --seconds 90 --speed 1
