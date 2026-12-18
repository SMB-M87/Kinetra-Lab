#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
py() { python3 -B "$here/video_draft.py" "$@"; }

command=$1 version=$2 section=$3
shift 3
title=$(py title "$version")

id=$(gh api "repos/$GH_REPO/releases?per_page=100" \
    --jq "[.[] | select(.draft and .name == \"$title\")] | sort_by(.created_at) | .[0].id // empty")

case $command in
commit)
    [[ -n $id ]] && gh api "repos/$GH_REPO/releases/$id" --jq '.body // ""' | py commit "$section"
    exit 0
    ;;
put) ;;
*)
    sed -n '2,13p' "$0" >&2
    exit 2
    ;;
esac

notes=$1
shift
old=""
[[ -z $id ]] || old=$(gh api "repos/$GH_REPO/releases/$id" --jq '.body // ""')
body=$(py splice "$version" "$section" "$GITHUB_SHA" "$notes" <<< "$old")
if [[ -z $id ]]; then
    id=$(gh api -X POST "repos/$GH_REPO/releases" -f tag_name="$(py tag "$version")" -f name="$title" \
        -f target_commitish="$GITHUB_SHA" -F draft=true -F prerelease=false -f body="$body" --jq .id)
else
    gh api -X PATCH "repos/$GH_REPO/releases/$id" -f name="$title" -F draft=true \
        -f target_commitish="$GITHUB_SHA" -f body="$body" > /dev/null
fi

for file in "$@"; do
    name=${file##*/}
    for asset in $(gh api "repos/$GH_REPO/releases/$id/assets?per_page=100" \
            --jq ".[] | select(.name == \"$name\") | .id"); do
        gh api -X DELETE "repos/$GH_REPO/releases/assets/$asset"
    done
    case $name in
    *.mp4) type=video/mp4 ;;
    *.png) type=image/png ;;
    *.json) type=application/json ;;
    *) type=text/plain ;;
    esac
    gh api -X POST "https://uploads.github.com/repos/$GH_REPO/releases/$id/assets?name=$name" \
        -H "Content-Type: $type" --input "$file" --jq .name
done
gh api "repos/$GH_REPO/releases/$id" --jq .html_url
