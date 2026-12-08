#!/usr/bin/env bash
# Writes into a version's draft release "Video vX.Y.Z", which holds the version's tour video and
# shorts out of the public's sight; tour.yml and shorts.yml call it. See README.md#versions.
#
# Usage:
#   video_draft.sh put VERSION SECTION NOTES FILE...
#       Finds the draft, or creates it, replaces its files named like FILE..., and replaces
#       SECTION (tour or shorts) of its text with NOTES, marked with this commit. Prints its link.
#   video_draft.sh commit VERSION SECTION
#       Prints the commit SECTION of the draft was rendered from, or nothing.
#
# VERSION may be empty: "Video preview". Needs GH_TOKEN, GH_REPO and GITHUB_SHA, as in a workflow.
# The draft is never published: a draft is seen only by people with push access, and its tag is
# not created until it is published.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
py() { python3 -B "$here/video_draft.py" "$@"; }

command=$1 version=$2 section=$3
shift 3
title=$(py title "$version")

# A draft is not found by its tag (GET releases/tags/... returns only published ones), and the
# list may give its tag as "untagged-...": it is found by its title, the oldest first.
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
    # A file of an earlier render with this name is replaced.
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
