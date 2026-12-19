#!/usr/bin/env bash
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
silent=false
version=
voice=$repository/.docs/voice
while [[ ${1:-} == --* ]]; do
    case $1 in
    --silent)
        silent=true
        shift
        ;;
    --version | --voice)
        if (($# < 2)); then
            echo "capture_tour: $1 needs a value" >&2
            exit 1
        fi
        if [[ $1 == --version ]]; then version=$2; else voice=$2; fi
        shift 2
        ;;
    *)
        echo "capture_tour: unknown option $1" >&2
        exit 1
        ;;
    esac
done
build=${1:-$repository/build-graphics}
output=${2:-$repository/.docs/kinetra-lab-tour.mp4}
tool="$build/kinetra_capture"
tools=$repository/tools/capture

if [[ $version == v0.2.0 && $silent == false ]]; then
    exec bash "$tools/releases/v0_2_0/film.sh" "$build" "$output" "$voice"
fi

if [[ ! -x $tool ]]; then
    echo "capture_tour: $tool not found; build it with: cmake --build --preset graphics --target kinetra_capture" >&2
    exit 1
fi
for program in ffmpeg python3; do
    if ! command -v "$program" > /dev/null; then
        echo "capture_tour: $program not found; the video needs it" >&2
        exit 1
    fi
done
if ! $silent; then
    for file in "$voice/venv/bin/python" "$voice/kokoro-v1.0.onnx" "$voice/voices-v1.0.bin"; do
        if [[ ! -e $file ]]; then
            echo "capture_tour: $file not found; set the voice up with tools/capture/setup_voice.sh," \
                "or pass --silent for a trial without it" >&2
            exit 1
        fi
    done
fi

mkdir -p "$(dirname "$output")"
work=$(mktemp -d "$(dirname "$output")/.tour.XXXXXX")
trap 'rm -rf "$work"' EXIT

read -r size rate < <("$tool" --tour-format)

"$tool" --tour - --transcript "$work/transcript.json" 2> >(grep -v '^MESA' >&2) |
    ffmpeg -loglevel error -y -f rawvideo -pixel_format rgb24 -video_size "$size" -framerate "$rate" -i - \
        -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart "$work/picture.mp4"

python3 "$tools/tour_text.py" title "$work/transcript.json" ${version:+--version "$version"} > "$work/title.txt"
python3 "$tools/tour_text.py" description "$work/transcript.json" ${version:+--version "$version"} \
    > "$work/description.txt"

if $silent; then
    mv "$work/picture.mp4" "$work/tour.mp4"
else
    "$voice/venv/bin/python" "$tools/tour_voice.py" "$work/transcript.json" "$work/voice.wav" \
        --model "$voice/kokoro-v1.0.onnx" --voices "$voice/voices-v1.0.bin"
    ffmpeg -loglevel error -y -i "$work/picture.mp4" -i "$work/voice.wav" -map 0:v -map 1:a \
        -c:v copy -af loudnorm=I=-16:TP=-1.5:LRA=11 -c:a aac -b:a 128k -ar 48000 \
        -movflags +faststart "$work/tour.mp4"
fi

name=${output%.*}
mv "$work/tour.mp4" "$output"
mv "$work/title.txt" "$name-title.txt"
mv "$work/description.txt" "$name-description.txt"
mv "$work/transcript.json" "$name-transcript.json"
echo "$output $(du -h "$output" | cut -f1)"
echo "$name-title.txt: $(cat "$name-title.txt")"
echo "$name-description.txt: $(wc -m < "$name-description.txt") characters"

"$tools/tour_thumbnail.sh" "$output"
