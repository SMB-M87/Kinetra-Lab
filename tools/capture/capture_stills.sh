#!/usr/bin/env bash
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
