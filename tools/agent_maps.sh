#!/usr/bin/env bash
# Writes the agent maps of Lab and of the Kinetra submodule with Kinetra's tools/agent_map.py.
# .claude/settings.json runs it as a SessionStart hook after tools/cloud_setup.sh, in one
# command, because an event's hooks run in parallel and the submodule may not be loaded yet.
#
# Usage: tools/agent_maps.sh
#   Writes docs/agent-map.md and external/Kinetra/docs/agent-map.md, both gitignored. Skips
#   with one line when the submodule lacks the tool. Always exits 0.
set -uo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 0
tool=external/Kinetra/tools/agent_map.py
if [[ ! -f "$tool" ]]; then
    echo "Agent maps not written: $tool is missing (git submodule update --init --recursive)."
    exit 0
fi
python3 -B "$tool" --root . || true
python3 -B "$tool" --root external/Kinetra || true
