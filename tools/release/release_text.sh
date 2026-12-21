#!/usr/bin/env bash
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
pull_requests=false
if [[ ${1:-} == --pull-requests ]]; then
    pull_requests=true
    shift
fi
if (($# != 1)); then
    echo "Usage: tools/release/release_text.sh [--pull-requests] VERSION" >&2
    exit 1
fi
version=$1
page=$repository/docs/releases/$version.md
slug=${GH_REPO:-SMB-M87/Kinetra-Lab}

if [[ ! -f $page ]]; then
    echo "release_text: docs/releases/$version.md not found; a version's text is normally written before its tag" >&2
    exit 1
fi

awk -v main="github.com/$slug/(blob|tree)/main/" -v tag="$version" '
    NR == 1 && /^# / { next }
    !started && /^[[:space:]]*$/ { next }
    {
        started = 1
        while (match($0, main)) {
            kind = substr($0, RSTART, RLENGTH)
            sub(/main\/$/, tag "/", kind)
            $0 = substr($0, 1, RSTART - 1) kind substr($0, RSTART + RLENGTH)
        }
        print
    }
' "$page"

if $pull_requests; then
    list=$(gh api -X POST "repos/$slug/releases/generate-notes" -f tag_name="$version" --jq .body)
    printf '\n<details>\n<summary>Every pull request in this version</summary>\n\n%s\n\n</details>\n' "$list"
fi
