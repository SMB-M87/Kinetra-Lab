#!/usr/bin/env bash
# Packages a web build (the "web" CMake preset) into the site GitHub Pages serves: the
# launcher's page as index.html, kinetra.js and kinetra.wasm, and what makes it installable
# (a manifest, a service worker and icons, from tools/release/web/), with the licenses. See
# tools/release/README.md.
#
# Usage: tools/release/package_web.sh <build-dir> <site-dir> [version]
#
# The version names the service worker's cache, so each version replaces the last one's
# files on a phone; it defaults to the commit.
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "usage: $0 <build-dir> <site-dir> [version]" >&2
    exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
web="$root/tools/release/web"
build="$(cd "$1" && pwd)"
site="$2"
version="${3:-$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo unknown)}"

for file in kinetra.html kinetra.js kinetra.wasm; do
    if [[ ! -f "$build/$file" ]]; then
        echo "missing $build/$file; build the launcher with the web preset first" >&2
        exit 1
    fi
done
# sed, not head: under pipefail, head exiting first would fail the pipeline.
json_license="$(find "$build/_deps" -maxdepth 2 -path '*nlohmann_json*' -name 'LICENSE*' | sed -n 1p)"
if [[ -z "$json_license" ]]; then
    echo "missing the nlohmann_json license in $build/_deps" >&2
    exit 1
fi
if ! grep -q '</head>' "$build/kinetra.html"; then
    echo "$build/kinetra.html has no </head> to put the site's tags before" >&2
    exit 1
fi

rm -rf "$site"
mkdir -p "$site/licenses"
cp "$build/kinetra.js" "$build/kinetra.wasm" "$site/"
cp "$web/manifest.webmanifest" "$web/icon-192.png" "$web/icon-512.png" "$site/"
sed "s/@VERSION@/$version/" "$web/sw.js" > "$site/sw.js"
# The page: Kinetra's shell as built, with the site's tags at the end of its head and the
# program's name as its title.
python3 - "$build/kinetra.html" "$web/head.html" "$site/index.html" <<'PY'
import re
import sys

page = open(sys.argv[1], encoding="utf-8").read()
head = open(sys.argv[2], encoding="utf-8").read()
page = re.sub(r"<title>[^<]*</title>", "<title>Kinetra-Lab</title>", page, count=1)
page = page.replace("</head>", head + "</head>", 1)
open(sys.argv[3], "w", encoding="utf-8").write(page)
PY
cp "$root/LICENSE" "$site/licenses/Kinetra-Lab.txt"
cp "$root/external/Kinetra/LICENSE" "$site/licenses/Kinetra.txt"
cp "$json_license" "$site/licenses/nlohmann_json.txt"
# SDL2 comes from Emscripten's port, built in its cache.
sdl_license="$(find "${EM_CACHE:-${EMSDK:-/nonexistent}/upstream/emscripten/cache}" -maxdepth 4 -path '*sdl2*' -name LICENSE.txt 2>/dev/null | sed -n 1p || true)"
if [[ -n "$sdl_license" ]]; then
    cp "$sdl_license" "$site/licenses/SDL2.txt"
fi

echo "$site ($version)"
