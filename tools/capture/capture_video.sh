#!/usr/bin/env bash
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
releases=$repository/tools/capture/releases
usage="usage: capture_video.sh [--check] VERSION [BUILD [OUTPUT_DIRECTORY [VOICE_DIRECTORY]]]"

check=false
if [[ ${1:-} == --check ]]; then
    check=true
    shift
fi
if (($# < 1 || $# > 4)); then
    echo "$usage" >&2
    exit 2
fi
version=$1
if [[ ! $version =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "capture_video: \"$version\" is not a version such as v0.3.0" >&2
    exit 2
fi
folder=${version//./_}
film=$releases/$folder/film.sh
if [[ ! -f $film ]]; then
    echo "capture_video: $version has no video: tools/capture/releases/$folder/film.sh does not exist" >&2
    exit 1
fi
if $check; then exit 0; fi

build=${2:-$repository/build-graphics}
output=${3:-$repository/.docs/video/$version}
voice=${4:-$repository/.docs/voice}
for program in ffmpeg python3; do
    if ! command -v "$program" > /dev/null; then
        echo "capture_video: $program not found; the video needs it" >&2
        exit 1
    fi
done
if [[ ! -d $build ]]; then
    echo "capture_video: $build not found; configure it with: cmake --preset graphics" >&2
    exit 1
fi
mkdir -p "$output"
output=$(cd "$output" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fresh=$work/$(basename "$output")
mkdir "$fresh"
bash "$film" "$build" "$fresh" "$voice"
if ! compgen -G "$fresh/*.mp4" > /dev/null; then
    echo "capture_video: $version's film.sh wrote no video" >&2
    exit 1
fi
cp -r "$fresh/." "$output"
