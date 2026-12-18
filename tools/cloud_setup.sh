#!/usr/bin/env bash
# Prepares a Claude Code cloud session to build Kinetra-Lab: loads the Kinetra submodule when
# the checkout lacks it, then runs Kinetra's tools/cloud_setup.sh with Lab's own package,
# nlohmann JSON. .claude/settings.json runs it as a SessionStart hook. See
# https://github.com/SMB-M87/Kinetra/wiki/Tools#cloud_setupsh.
#
# Usage: tools/cloud_setup.sh
#   Does nothing outside a cloud session (CLAUDE_CODE_REMOTE other than "true"). Always exits
#   0 and prints one line, which Claude Code adds to the agent's context.
set -uo pipefail

[[ "${CLAUDE_CODE_REMOTE:-}" == "true" ]] || exit 0
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 0
log="${TMPDIR:-/tmp}/kinetra-cloud-setup.log"

# Only a checkout without the submodule: on a resumed session the agent may have moved it on
# purpose, and git submodule update would reset it to the commit Lab records.
if [[ ! -e external/Kinetra/.git ]]; then
    if ! timeout -k 10 180 git submodule update --init --recursive >> "$log" 2>&1; then
        echo "Cloud setup failed: git submodule update --init --recursive did not finish." \
            "Log: $log. Run it by hand, then tools/cloud_setup.sh."
        exit 0
    fi
fi
kinetra_setup=external/Kinetra/tools/cloud_setup.sh
if [[ ! -f "$kinetra_setup" ]]; then
    # A submodule moved to a Kinetra commit from before the script, or an interrupted checkout.
    # The version comes from Lab's own CI, which this commit holds, not from a Kinetra page
    # that an old commit may not have.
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
# i4sim needs nlohmann JSON in every build, headless included. The README's Debian and Ubuntu
# row and CI's Ubuntu step install Kinetra's set plus the same Lab packages; change all three
# together.
exec bash "$kinetra_setup" nlohmann-json3-dev
