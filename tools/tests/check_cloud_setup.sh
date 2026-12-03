#!/usr/bin/env bash
# Checks Lab's tools/cloud_setup.sh in a scratch copy of the parts it reads: silent outside a
# cloud session, and for a Kinetra commit without its setup script a message that names
# CI's clang-format version, or where to find it when the workflow is missing.
set -euo pipefail

lab="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
scratch="$(mktemp -d)"
trap 'rm -rf -- "$scratch"' EXIT
version="$(sed -n 's/^  CLANG_FORMAT_VERSION: "\(.*\)"$/\1/p' "$lab/.github/workflows/ci.yml")"
[[ -n "$version" ]] || { echo "ci.yml names no CLANG_FORMAT_VERSION" >&2; exit 1; }

mkdir -p "$scratch/tools" "$scratch/.github/workflows" "$scratch/external/Kinetra"
cp "$lab/tools/cloud_setup.sh" "$scratch/tools/"
cp "$lab/.github/workflows/ci.yml" "$scratch/.github/workflows/"
# A loaded submodule at a commit from before Kinetra's script.
touch "$scratch/external/Kinetra/.git"
export TMPDIR="$scratch"

output="$(CLAUDE_CODE_REMOTE=false bash "$scratch/tools/cloud_setup.sh")"
[[ -z "$output" ]] || { echo "Output outside a cloud session: $output" >&2; exit 1; }

output="$(CLAUDE_CODE_REMOTE=true bash "$scratch/tools/cloud_setup.sh")"
[[ "$output" == 'Cloud setup failed: external/Kinetra has no tools/cloud_setup.sh'* ]] \
    || { echo "Unexpected message: $output" >&2; exit 1; }
[[ "$output" == *"clang-format $version (pip install clang-format==$version)"* ]] \
    || { echo "The message does not name clang-format $version: $output" >&2; exit 1; }
[[ "$output" != *development.md* ]] || { echo "The message points to a Kinetra page: $output" >&2; exit 1; }

rm "$scratch/.github/workflows/ci.yml"
output="$(CLAUDE_CODE_REMOTE=true bash "$scratch/tools/cloud_setup.sh")"
[[ "$output" == *'CLANG_FORMAT_VERSION in .github/workflows/ci.yml'* ]] \
    || { echo "Without the workflow the message does not say where the version is: $output" >&2; exit 1; }
echo "cloud_setup.sh: checks passed"
