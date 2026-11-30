#!/usr/bin/env bash
# Temporary probe for the roadmap item "Golden tests on Windows". Run from the repository root:
#   tools/windows_math_probe/run.sh
# It prints the per-function hashes of probe.cpp, then builds the golden suites with wrap.cpp
# linked in and prints what each recorded case gives under each replacement mask.
set -euo pipefail
here=tools/windows_math_probe
out=build-probe
mkdir -p "$out"
root=$(pwd)
if command -v cygpath > /dev/null; then root=$(cygpath -m "$root"); fi

echo "== functions"
g++ -O2 -std=c++20 -fno-builtin "$here/probe.cpp" -o "$out/probe"
"$out/probe"

echo "== cases"
g++ -O2 -std=c++20 -c "$here/wrap.cpp" -o "$out/wrap.o"
wraps=-Wl,--wrap=sinf,--wrap=cosf,--wrap=sincosf,--wrap=expf,--wrap=powf,--wrap=hypot,--wrap=atan2,--wrap=asin
cmake -S . -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKINETRA_LAB_BUILD_RUNTIME=OFF \
    "-DKINETRA_SOURCE_DIR=$root/external/Kinetra" \
    "-DCMAKE_CXX_STANDARD_LIBRARIES=$wraps $root/$out/wrap.o" > /dev/null
cmake --build "$out" --target kinetra_demo_crowd_characterization_tests kinetra_i4sim_golden_tests \
    kinetra_i4sim_pressure_tests kinetra_dotio_tests > /dev/null

# One line per case that leaves its recorded value: the mask, then the value it gives.
for mask in 0 1 2 3 4 7 8 16 31 32 64 96 99 103 127; do
    for run in "kinetra_demo_crowd_characterization_tests" "kinetra_i4sim_golden_tests" \
        "kinetra_i4sim_pressure_tests" "kinetra_dotio_tests -tc=*recorded*fingerprint*"; do
        # shellcheck disable=SC2086
        KINETRA_PROBE_MASK=$mask "$out"/$run 2>&1 |
            sed -n -E 's/^TEST CASE:  (.*)$/\1/p; s/^  values: CHECK\( (.*) == .*$/    \1/p' |
            sed "s/^/mask=$mask ${run%% *}: /" || true
    done
    echo "mask=$mask done"
done
