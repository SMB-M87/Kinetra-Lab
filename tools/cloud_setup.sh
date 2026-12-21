#!/usr/bin/env bash
set -uo pipefail

[[ "${CLAUDE_CODE_REMOTE:-}" == "true" ]] || exit 0
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 0
log="${TMPDIR:-/tmp}/kinetra-cloud-setup.log"

if [[ ! -e external/Kinetra/.git ]]; then
    if ! timeout -k 10 180 git submodule update --init --recursive >> "$log" 2>&1; then
        echo "Cloud setup failed: git submodule update --init --recursive did not finish." \
            "Log: $log. Run it by hand, then tools/cloud_setup.sh."
        exit 0
    fi
fi
kinetra_setup=external/Kinetra/tools/cloud_setup.sh
if [[ ! -f "$kinetra_setup" ]]; then
    version=$(sed -n 's/^  CLANG_FORMAT_VERSION: "\(.*\)"$/\1/p' .github/workflows/ci.yml 2> /dev/null)
    if [[ -n "$version" ]]; then
        clang_format="clang-format $version (pip install clang-format==$version)"
    else
        clang_format="the clang-format version that CLANG_FORMAT_VERSION in .github/workflows/ci.yml names"
    fi
    echo "Cloud setup failed: external/Kinetra has no tools/cloud_setup.sh: its commit predates" \
        "the script, or its checkout is incomplete (git submodule update --init --recursive)." \
        "Install the packages of the README's quick start and $clang_format by hand."
    exit 0
fi
exec bash "$kinetra_setup" nlohmann-json3-dev
