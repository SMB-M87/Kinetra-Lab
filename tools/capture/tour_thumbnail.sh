#!/usr/bin/env bash
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
default_video=$repository/.docs/kinetra-lab-tour.mp4
video=${1:-$default_video}
video_name=$(basename "$video")
if [[ $(realpath -m "$video") == "$(realpath -m "$default_video")" ]]; then
    default_output=$repository/docs/media/kinetra-lab-tour-thumbnail.png
else
    default_output=$(dirname "$video")/${video_name%.*}-thumbnail.png
fi
output=${2:-$default_output}

moments=(245 444 633 700)

if [[ ${#moments[@]} -ne 4 ]]; then
    echo "tour_thumbnail: the mosaic needs four moments, not ${#moments[@]}" >&2
    exit 1
fi

tile_width=640
tile_height=360
width=$((2 * tile_width))
height=$((2 * tile_height))

if [[ ! -f $video ]]; then
    echo "tour_thumbnail: $video not found; render it with tools/capture/capture_tour.sh" >&2
    exit 1
fi
if ! command -v ffmpeg > /dev/null || ! command -v ffprobe > /dev/null; then
    echo "tour_thumbnail: ffmpeg and ffprobe not found; install ffmpeg" >&2
    exit 1
fi

duration=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$video")
for moment in "${moments[@]}"; do
    if ! awk -v moment="$moment" -v duration="$duration" 'BEGIN { exit !(moment < duration) }'; then
        echo "tour_thumbnail: moment ${moment} s lies past the end of $video (${duration} s)" >&2
        exit 1
    fi
done

radius=90
disc="lte(hypot(X-$tile_width,Y-$tile_height),$radius)"
triangle="gte(X,$tile_width-0.32*$radius)*lte(abs(Y-$tile_height),0.5*$radius*($tile_width+0.55*$radius-X)/(0.87*$radius))"
button="color=c=black@0:s=${width}x${height},format=rgba,geq=r='255*$triangle':g='255*$triangle':b='255*$triangle':a='if($triangle,255,if($disc,170,0))'[button]"

inputs=()
tiles=""
for index in "${!moments[@]}"; do
    inputs+=(-ss "${moments[$index]}" -i "$video")
    tiles+="[$index:v]scale=$tile_width:$tile_height:flags=lanczos[tile$index];"
done
mosaic="[tile0][tile1][tile2][tile3]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0[mosaic]"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

ffmpeg -loglevel error -y "${inputs[@]}" \
    -filter_complex "$tiles$mosaic;$button;[mosaic][button]overlay=format=auto" \
    -frames:v 1 "$work/thumbnail.png"

if [[ ! -s $work/thumbnail.png ]]; then
    echo "tour_thumbnail: ffmpeg wrote no picture" >&2
    exit 1
fi
mv "$work/thumbnail.png" "$output"
echo "$output $(du -h "$output" | cut -f1)"
