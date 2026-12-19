#!/usr/bin/env bash
set -uo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 0
tool=external/Kinetra/tools/agent_map.py
if [[ ! -f "$tool" ]]; then
    echo "Agent maps not written: $tool is missing (git submodule update --init --recursive)."
    exit 0
fi
python3 -B "$tool" --root . || true
python3 -B "$tool" --root external/Kinetra || true
