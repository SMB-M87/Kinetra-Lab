#!/usr/bin/env bash
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
export KINETRA_FILM_WORK=$(realpath -m "$2")
shift 2
repo=$(git -C "$script" rev-parse --show-toplevel)
patch="$script/../v0_2_0/director.patch"
mkdir -p "$KINETRA_FILM_WORK"
cmake --build "$build" --target kinetra_evo --parallel 3
if ! ctest --test-dir "$build" -L release-shot --no-tests=error --output-on-failure; then
    echo "A release-shot check failed: the scene no longer shows what its shot needs." >&2
    echo "Pick the scene again (its world and take lines in shoot.sh; README.md, Change it) before filming." >&2
    exit 1
fi
undo() {
    git -C "$repo" apply -R "$patch"
    cmake --build "$build" --target kinetra_evo --parallel 3 > /dev/null || true
}
git -C "$repo" apply "$patch"
trap undo EXIT
cmake --build "$build" --target kinetra_evo --parallel 3
cd "$repo"
bash "$script/shoot.sh" "$build/kinetra_evo" "$@"
