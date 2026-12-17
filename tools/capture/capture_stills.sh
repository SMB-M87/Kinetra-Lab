#!/usr/bin/env bash
# Refreshes the launcher's stills in launcher/previews: kinetra_capture --stills renders the
# still of each card of a lab's pages at seed 42, without the lab's own UI, as a 480 x 270 PNG,
# and the launcher embeds them when it is built (launcher/EmbedPreviews.cmake). Then rebuilds
# the capture tool, so a following capture_media.sh records the launcher with the new stills.
#
# Usage: tools/capture/capture_stills.sh [build-directory] [still...]
#   build-directory  a configured build with the runtime, relative to the current directory
#                    (default: build-graphics in the repository)
#   still            only these stills, such as demo-gravity (default: every card's, and the
#                    stills of cards that are gone are removed)
# Needs bash, CMake and a kinetra_capture binary in the build directory. The tool renders
# offscreen with software Mesa, so it needs no display and gives the same pixels every run.
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:-$repository/build-graphics}
shift || true
tool="$build/kinetra_capture"
previews="$repository/launcher/previews"

if [[ ! -x $tool ]]; then
    echo "capture_stills: $tool not found; build it with: cmake --build --preset graphics --target kinetra_capture" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

"$tool" --stills "$work" "$@" 2> >(grep -v '^MESA' >&2)
if (($# == 0)); then
    rm -f -- "$previews"/*.png
fi
cp -- "$work"/*.png "$previews"/
cmake --build "$build" --target kinetra_capture
