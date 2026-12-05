#!/usr/bin/env bash
# Sets up the voice of the tour video: a Python environment with the kokoro-onnx package and
# the Kokoro model files (Apache-2.0), which tour_voice.py speaks the tour's lines with. Run it
# once; capture_tour.sh then adds the voice to the video. The files (some 700 MB) go to the
# ignored .docs/ directory, never into Git.
#
# Usage: tools/capture/setup_voice.sh [directory]
#   directory  where the environment and the model go (default: .docs/voice in the repository)
# Needs bash, python3 with venv, curl and sha256sum, and access to pypi.org and github.com. A
# model file that is already there with the expected checksum is kept, so a second run is quick.
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
directory=${1:-$repository/.docs/voice}

# The model files of kokoro-onnx's release model-files-v1.0, with their SHA-256 checksums: a
# download that is cut off or changed stops here instead of giving the video another voice.
release=https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0
files=(kokoro-v1.0.onnx voices-v1.0.bin)
checksums=(
    7d5df8ecf7d4b1878015a32686053fd0eebe2bc377234608764cc0ef3636a6c5
    bca610b8308e8d99f32e6fe4197e7ec01679264efed0cac9140fe9c29f1fbf7d
)

for program in python3 curl sha256sum; do
    if ! command -v "$program" > /dev/null; then
        echo "setup_voice: $program not found" >&2
        exit 1
    fi
done

mkdir -p "$directory"
if [[ ! -x $directory/venv/bin/python ]]; then
    python3 -m venv "$directory/venv"
fi
"$directory/venv/bin/python" -m pip install --quiet --disable-pip-version-check \
    -r "$repository/tools/capture/voice-requirements.txt"

for index in "${!files[@]}"; do
    name=${files[$index]}
    file=$directory/$name
    if [[ -f $file ]] && echo "${checksums[$index]}  $file" | sha256sum --check --status; then
        echo "$file is up to date"
        continue
    fi
    curl --fail --location --silent --show-error --retry 3 --output "$file.part" "$release/$name"
    if ! echo "${checksums[$index]}  $file.part" | sha256sum --check --status; then
        rm -f "$file.part"
        echo "setup_voice: $name from $release does not have the expected checksum" >&2
        exit 1
    fi
    mv "$file.part" "$file"
    echo "$file $(du -h "$file" | cut -f1)"
done
