#!/usr/bin/env bash
# Records the footage of the v0.3.0 video so far: runs the release-shot checks of this build first,
# applies the v0.2.0 video's director to Evo for this build only, films the shots of shoot.sh and
# takes the director off again. See README.md.
#
# Usage: footage.sh BUILD-DIRECTORY OUTPUT-DIRECTORY [SHOT...]
set -euo pipefail
script=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1")
export KINETRA_FILM_WORK=$(realpath -m "$2")
shift 2
repo=$(git -C "$script" rev-parse --show-toplevel)
patch="$script/../v0_2_0/director.patch"
mkdir -p "$KINETRA_FILM_WORK"
# The release-shot checks grow the scenes headless with Evo as it is, without the director, and
# require what the shots show; they test the choice of scene, so they run here and in no CI run.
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
# The schools read the blueprints from the repository.
cd "$repo"
bash "$script/shoot.sh" "$build/kinetra_evo" "$@"
