#!/usr/bin/env bash
# Prints a Markdown table of the site's files with their size as stored and gzipped (as GitHub
# Pages serves them), and the total of each. For the job summaries of CI and Release.
#
# Usage: tools/web/download_size.sh <site-dir>
set -euo pipefail

site="${1:?usage: $0 <site-dir>}"
echo "### Web page: the download"
echo "| File | Bytes | Gzip bytes |"
echo "| --- | ---: | ---: |"
total=0
total_gzip=0
for file in "$site"/index.html "$site"/kinetra.js "$site"/kinetra.wasm "$site"/sw.js "$site"/manifest.webmanifest "$site"/icon-*.png; do
    [[ -f "$file" ]] || continue
    bytes=$(stat -c %s "$file")
    gzip_bytes=$(gzip -9 -c "$file" | wc -c)
    total=$((total + bytes))
    total_gzip=$((total_gzip + gzip_bytes))
    echo "| $(basename "$file") | $bytes | $gzip_bytes |"
done
echo "| **total** | **$total** | **$total_gzip** |"
echo
