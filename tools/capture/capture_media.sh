#!/usr/bin/env bash
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:-$repository/build-graphics}
shift || true
tool="$build/kinetra_capture"
media="$repository/docs/media"
kinetra_media="$repository/external/Kinetra/docs/media"

if [[ ! -x $tool ]]; then
    echo "capture_media: $tool not found; build it with: cmake --build --preset graphics --target kinetra_capture" >&2
    exit 1
fi
if ! command -v ffmpeg > /dev/null; then
    echo "capture_media: ffmpeg not found; install it to turn the clips into GIFs" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

capture_scenes() {
    "$tool" "$work" "$@" 2> >(grep -v '^MESA' >&2)
}

launcher_scenes=()
if (($# == 0)); then
    capture_scenes
    launcher_scenes=(launcher ui-launcher)
else
    other_scenes=()
    for scene in "$@"; do
        case "$scene" in
            launcher|ui-launcher) launcher_scenes+=("$scene") ;;
            *) other_scenes+=("$scene") ;;
        esac
    done
    if ((${#other_scenes[@]})); then
        capture_scenes "${other_scenes[@]}"
    fi
fi

if ((${#launcher_scenes[@]})); then
    cmake --build "$build" --target kinetra_capture
    rm -rf -- "$work/kinetra/ui-launcher"
    capture_scenes "${launcher_scenes[@]}"
fi

shopt -s nullglob

encode_clips() {
    local clip name
    for clip in "$1"/*/; do
        [[ -f $clip/framerate ]] || continue
        name=$(basename "$clip")
        ffmpeg -loglevel error -y -framerate "$(< "$clip/framerate")" -i "$clip/frame-%04d.png" \
            -vf "split[a][b];[a]palettegen=stats_mode=full[p];[b][p]paletteuse=dither=none:diff_mode=rectangle" \
            -loop 0 "$1/$name.gif"
    done
}

copy_media() {
    local files=("$1"/*.png "$1"/*.gif) file
    ((${#files[@]})) || return 0
    cp "${files[@]}" "$2/"
    for file in "${files[@]}"; do
        echo "${2#"$repository"/}/$(basename "$file") $(du -h "$file" | cut -f1)"
    done
}

encode_clips "$work"
encode_clips "$work/kinetra"
copy_media "$work" "$media"
if [[ -d $work/kinetra ]]; then
    if [[ ! -d $kinetra_media ]]; then
        echo "capture_media: $kinetra_media not found; run: git submodule update --init --recursive" >&2
        exit 1
    fi
    copy_media "$work/kinetra" "$kinetra_media"
fi
