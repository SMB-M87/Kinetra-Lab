#!/usr/bin/env bash
# Compares this checkout with origin/main on an experiment: builds kinetra_bench from both in
# Release, runs the experiment with each, and pairs the two outputs with `kinetra_bench compare`,
# each variant of main's output against the same variant of this checkout's. Prints report.md and
# exits with compare's status: 0 every variant better or equivalent, 1 one worse, 3 one
# inconclusive, 2 invalid input or a failed build or run.
#
# Usage: tools/bench/compare_with_main.sh EXPERIMENT [--base REF] [--output DIR] [-- RUN OPTIONS]
#
#   --base REF    the build to compare with, instead of origin/main (fetched first); any commit
#                 or branch, also HEAD for an A/A comparison of this commit with itself
#   --output DIR  where the outputs go, instead of build-compare/<experiment>: DIR/baseline,
#                 DIR/candidate, and comparison.csv and report.md in DIR
#   RUN OPTIONS   passed to both runs, such as --jobs 1 or --scenario 3840x2400
#
# The base is checked out as a Git worktree in build-compare/base and built there with the
# release preset; later calls reuse it. This checkout is built with the release preset too, so
# the candidate includes uncommitted changes. Both builds run this checkout's experiment file, so
# both outputs ran the same experiment. The base must have `compare`'s run.json: a commit from
# before the comparison cannot be the base.
set -euo pipefail

usage() {
    sed -n '/^# Usage:/,/^# The base/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2
    exit 2
}

[ $# -ge 1 ] || usage
experiment=$1
shift
base=origin/main
output=
run_options=()
while [ $# -gt 0 ]; do
    case $1 in
    --base)
        [ $# -ge 2 ] || usage
        base=$2
        shift 2
        ;;
    --output)
        [ $# -ge 2 ] || usage
        output=$2
        shift 2
        ;;
    --)
        shift
        run_options=("$@")
        break
        ;;
    *) usage ;;
    esac
done

[ -f "$experiment" ] || { echo "compare_with_main.sh: no experiment $experiment" >&2; exit 2; }
root=$(git rev-parse --show-toplevel)
experiment=$(cd "$(dirname "$experiment")" && pwd)/$(basename "$experiment")
name=$(basename "$experiment" .json)
output=${output:-$root/build-compare/$name}
work=$root/build-compare/base

if [ "$base" = origin/main ]; then
    git -C "$root" fetch --quiet origin main
fi
commit=$(git -C "$root" rev-parse --verify "$base^{commit}")

echo "== Base $base ($commit) in $work"
if [ -e "$work/.git" ]; then
    git -C "$work" checkout --quiet --detach "$commit"
else
    git -C "$root" worktree add --detach "$work" "$commit"
fi
git -C "$work" submodule update --init --recursive
(cd "$work" && cmake --preset release >/dev/null && cmake --build --preset release --target kinetra_bench)

echo "== Candidate: this checkout"
(cd "$root" && cmake --preset release >/dev/null && cmake --build --preset release --target kinetra_bench)

# A run exits with 1 or 3 when the experiment has a baseline and a variant is worse or
# inconclusive against it; only 2 is a failure here.
run() {
    local status=0
    "$1/build-release/kinetra_bench" run "$experiment" --output "$2" "${run_options[@]}" || status=$?
    if [ "$status" -eq 2 ]; then
        echo "compare_with_main.sh: the run with $1's build failed" >&2
        exit 2
    fi
}

rm -rf "$output/baseline" "$output/candidate"
echo "== Running with the base"
run "$work" "$output/baseline"
echo "== Running with this checkout"
run "$root" "$output/candidate"
echo "== Comparing"
exec "$root/build-release/kinetra_bench" compare "$output/baseline" "$output/candidate" --output "$output"
