#!/usr/bin/env bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repository=$(cd "$here/../../.." && pwd)
voice=${KINETRA_FILM_VOICE:-$repository/.docs/voice}
output=${1:-$repository/.docs/voices}
page=${2:-}

bash "$repository/tools/capture/setup_voice.sh" "$voice"
mkdir -p "$output"
if [[ -z $page ]]; then
    page=$output/benchmark.md
    git -C "$repository" fetch --quiet origin wiki
    git -C "$repository" show FETCH_HEAD:tools/capture/Tools-capture-script-benchmark.md > "$page"
fi
"$voice/venv/bin/python" -B "$here/compare.py" "$page" "$voice" "$output"
echo "$output/index.html"
