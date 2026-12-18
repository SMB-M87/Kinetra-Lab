#!/usr/bin/env bash
set -uo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <base> <head>" >&2
    exit 2
fi
base="$1"
head="$2"
docs='(\.md$|^docs/|^\.agents/|^\.github/ISSUE_TEMPLATE/|^$)'
read_anyway='(^README\.md$|^docs/media/|^labs/i4sim/blueprints/|^labs/evo/docs/ui-study\.md$)'
kinetra_unread='(\.md$|^docs/|^\.agents/|^\.claude/|^\.codex/config\.toml$|^\.github/|^tools/|^$)'
kinetra_read_anyway='(^README\.md$|^docs/media/)'

build() {
    echo "build: $1" >&2
    echo true
    exit 0
}

git cat-file -e "$base^{commit}" 2> /dev/null || build "base $base is not a commit here"
git cat-file -e "$head^{commit}" 2> /dev/null || build "head $head is not a commit here"
git merge-base --is-ancestor "$base" "$head" 2> /dev/null || build "$base is not an ancestor of $head"

files="$(git diff --no-renames --name-only "$base" "$head")" || build "git diff $base $head failed"
printf 'Lab %s..%s changed:\n%s\n' "$base" "$head" "${files:-(nothing)}" >&2

left=""
keep_outside() {
    local status=0
    left="$(grep -v -E -e "$1" <<< "$2")" || status=$?
    [[ $status -le 1 ]] || build "grep failed (status $status) on $1"
}

has_match() {
    local status=0
    grep -q -E -e "$1" <<< "$2" || status=$?
    [[ $status -le 1 ]] || build "grep failed (status $status) on $1"
    return "$status"
}

keep_outside "^external/Kinetra\$|$docs" "$files"
[[ -z "$left" ]] || build "Lab files outside Markdown, docs/, .agents/ and the issue forms changed"
if has_match "$read_anyway" "$files"; then
    build "README.md, docs/media/ or labs/i4sim/blueprints/ changed, which a test reads or the build copies"
fi

if has_match '^external/Kinetra$' "$files"; then
    old="$(git rev-parse "$base:external/Kinetra")" || build "no Kinetra pointer at $base"
    new="$(git rev-parse "$head:external/Kinetra")" || build "no Kinetra pointer at $head"
    url="$(git show "$head:.gitmodules" | git config -f - submodule.external/Kinetra.url)" \
        || build "no Kinetra URL in .gitmodules at $head"
    kinetra="$(mktemp -d)"
    trap 'rm -rf "$kinetra"' EXIT
    git clone -q --filter=blob:none --no-checkout "$url" "$kinetra" || build "could not clone Kinetra from $url"
    kfiles="$(git -C "$kinetra" diff --no-renames --name-only "$old" "$new")" \
        || build "could not diff Kinetra $old..$new"
    printf 'Kinetra %s..%s changed:\n%s\n' "$old" "$new" "${kfiles:-(nothing)}" >&2
    if has_match "$kinetra_read_anyway" "$kfiles"; then
        build "Kinetra's README.md or docs/media/ changed, which kinetra_capture_tests reads"
    fi
    keep_outside "$kinetra_unread" "$kfiles"
    [[ -z "$left" ]] || build "Kinetra files outside the build-free paths changed: $left"
fi

echo "skip: all changed paths are build-free" >&2
echo false
