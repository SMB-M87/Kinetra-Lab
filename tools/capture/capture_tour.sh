#!/usr/bin/env bash
# Renders the tour video: kinetra_capture plays the tour through the launcher, its three
# applications and Evo, ffmpeg encodes its frames as H.264, and tour_voice.py speaks the tour's
# lines with a generated voice, at the frames the tour kept free for them. Next to the video it
# writes the title and the description for the upload, with the chapter list (tour_text.py), and
# the tour's transcript they come from. Then tour_thumbnail.sh makes the README thumbnail in
# docs/media, or next to a video written elsewhere. The video itself goes to YouTube, not into
# the repository: its default place is the ignored .docs/ directory, and .gitignore keeps *.mp4
# out of Git.
#
# Usage: tools/capture/capture_tour.sh [--silent] [--version V] [--voice DIRECTORY]
#                                      [build-directory] [output-file]
#   --silent         leave the voice out: a trial of the picture, not a video to publish
#   --version V      the release the video shows, such as v0.1.0, named in title and description
#   --voice DIR      the voice that setup_voice.sh set up (default: .docs/voice in the repository)
#   build-directory  a configured build with the runtime, relative to the current directory
#                    (default: build-graphics in the repository)
#   output-file      the video to write (default: .docs/kinetra-lab-tour.mp4); the texts go next
#                    to it under its name: -title.txt, -description.txt and -transcript.json
# Needs bash, python3, ffmpeg with libx264 and a kinetra_capture binary in the build directory,
# and for the voice one run of tools/capture/setup_voice.sh. The tool renders offscreen with
# software Mesa, so it needs no display. Two renders give the same frames, Dotio's part
# included, whose player reacts to the enemies.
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
# Before the long render: a video to publish has its voice.
if ! $silent; then
    for file in "$voice/venv/bin/python" "$voice/kokoro-v1.0.onnx" "$voice/voices-v1.0.bin"; do
        if [[ ! -e $file ]]; then
            echo "capture_tour: $file not found; set the voice up with tools/capture/setup_voice.sh," \
                "or pass --silent for a trial without it" >&2
            exit 1
        fi
    done
fi

# The work folder sits next to the output and comes first: when the output folder cannot be
# made or written, the run stops here instead of after the long render, when the EXIT trap
# would delete the video. The final mv is then a rename on one file system, not a copy.
mkdir -p "$(dirname "$output")"
work=$(mktemp -d "$(dirname "$output")/.tour.XXXXXX")
trap 'rm -rf "$work"' EXIT

# The tool says how large its raw frames are and how many there are per second.
read -r size rate < <("$tool" --tour-format)

# Raw RGB frames through a pipe: some forty thousand of them, 6 MB each. yuv420p and fast
# start make the file play in browsers; flat colors compress well at this quality.
"$tool" --tour - --transcript "$work/transcript.json" 2> >(grep -v '^MESA' >&2) |
    ffmpeg -loglevel error -y -f rawvideo -pixel_format rgb24 -video_size "$size" -framerate "$rate" -i - \
        -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart "$work/picture.mp4"

# The texts first: a chapter list the platform would not show stops the run before the voice.
python3 "$tools/tour_text.py" title "$work/transcript.json" ${version:+--version "$version"} > "$work/title.txt"
python3 "$tools/tour_text.py" description "$work/transcript.json" ${version:+--version "$version"} \
    > "$work/description.txt"

if $silent; then
    mv "$work/picture.mp4" "$work/tour.mp4"
else
    "$voice/venv/bin/python" "$tools/tour_voice.py" "$work/transcript.json" "$work/voice.wav" \
        --model "$voice/kokoro-v1.0.onnx" --voices "$voice/voices-v1.0.bin"
    # The picture is copied, not encoded again. The voice comes out some 8 dB quieter than
    # videos usually are, so it is brought to -16 LUFS, and becomes AAC at the 48 kHz players
    # expect.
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

# A new video gets a matching thumbnail, so the README never shows frames of an older tour; a
# trial render to another file gets its own thumbnail next to it (tour_thumbnail.sh).
"$tools/tour_thumbnail.sh" "$output"
