# Golden tests on Windows

Status: implemented · Branch: `ccr-d79fb786-lok928` · Kinetra branch: `feat/same-rounding-sin-cos-exp` · Related: the roadmap item *Golden tests on Windows*, which this branch closes, [Kinetra#103](https://github.com/SMB-M87/Kinetra/pull/103), [Windows tests](../windows.md#tests), [Linux beyond Arch](2026-11-22-linux-beyond-arch.md#open-points), [Kinetra's `math.h`](../../external/Kinetra/include/kinetra/simulation/math.h)

Five recorded cases, four of Demo's crowd and i4sim's RVO profile, were excluded on Windows because float functions of the C runtime round differently there than on glibc. A measurement on Linux and in the Windows job of CI names them: `sinf`, `cosf` and `expf`. Kinetra now offers `sin`, `cos` and `exp` that round the same on every C library, the simulation logic uses them, the five lines are recorded once more, and the Windows presets exclude no case.

## Table of contents

- [Problem](#problem)
- [How it was measured](#how-it-was-measured)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

The `windows` and `windows-native` test presets excluded the four cases of `kinetra_demo_crowd_characterization` and `kinetra_i4sim_golden:the experimental RVO profile reproduces its recorded summary` ([CMakePresets.json](../../CMakePresets.json)). Their summaries hash exact float trajectories, and since `kinetra::atan2` and `kinetra::asin` the five still differed on Windows while every other recorded case agreed. The suspects were `sinf`, `cosf`, `expf`, `powf` and `hypot`, the functions of the C library that the two suites still import; nobody had measured which.

**The functions differ, all of them.** A probe ran each function over a fixed set of inputs on Ubuntu 24.04 (glibc 2.39) and in CI's Windows job (MSYS2 UCRT64, GCC 16.2, the Universal C Runtime), and hashed the results. The table counts the inputs on which the float function differs from the double function rounded once to float, which is the correctly rounded value except in rare cases:

| Function | Inputs | glibc differs | Windows differs | Same on both |
| --- | --- | --- | --- | --- |
| `sinf` | 268,435,456: every float of magnitude 2^-12 to 16 | 2,356,992 | 145,284 | no |
| `cosf` | the same | 1,195,132 | 156,580 | no |
| `expf` | 251,658,240: every float of magnitude 2^-12 to 8 | 135,165 | 18,468 | no |
| `asinf` | 201,326,592: every float of magnitude 2^-12 to 1 | 4,581,700 | 2,352,772 | no |
| `atan2f` | 100,000,000 pairs up to 16 | 16,139,492 | 97 | no |
| `powf` | 100,000,000 pairs, base up to 16, exponent up to 8 | 63,967 | 9,184 | no |
| `hypot` (double) | 100,000,000 pairs | 0 | 14,433,648 | no |
| `sqrtf`, `roundf`, `llround`, `remainderf`, `fmodf` | 100 to 400 million each | 0 | 0 | yes |
| `sin`, `cos`, `exp`, `asin`, `atan2` (double), rounded once to float | the sets above | – | – | yes |

For `hypot` the comparison is glibc's own arithmetic written out, which glibc matches on every pair and Windows on 86%. The last row is what makes a remedy possible: the double functions themselves differ between the two libraries in their last bit, yet rounded once to float they agree on every input of these sets.

**Three of them move the five cases.** A shim linked with `-Wl,--wrap` replaced one function after another, by the double function rounded once (`hypot` by the written-out arithmetic), in the Demo suite, i4sim's golden and pressure suites and Dotio's fingerprint, on both platforms:

| Replaced | Linux: cases that leave their recorded value | Windows and Linux agree on every case |
| --- | --- | --- |
| nothing | none | no: the five differ |
| `sinf`, or `cosf`, or both | the four Demo cases and the RVO case (`sinf` alone: the streamed route case stays) | no |
| `expf` | the RVO case | no |
| `powf`, `hypot`, the double `atan2` or `asin` | none | no |
| `sinf`, `cosf` and `expf` | the five | **yes** |
| those three and any of the others | the five | yes |

With `sinf`, `cosf` and `expf` replaced, both platforms give the same five lines, and with any one of the three left out they do not. Demo's wanderers turn a heading into a direction every tick (`rotated()` in Kinetra's `math.h`), and its turned boxes take a sine and a cosine for every contact; `tangent_steer`, the steering of i4sim's experimental RVO profile, calls `cos`, `sin` and `exp` per neighbor. No other recorded case moves on either platform under any replacement: i4sim's nine other golden lines, its twenty pressure lines and Dotio's fingerprint stay.

`powf` and `hypot` differ between the libraries but reach no recorded case: `powf` is only the camera's zoom, and `hypot` is one length in `avoid_collisions` that is compared against the acceleration limit, where a last bit has not yet tipped a comparison.

## How it was measured

Two programs, in the commits `8e358af` and `fe73001` of this branch (`tools/windows_math_probe/`), which a later commit removed again. `git show fe73001:tools/windows_math_probe/run.sh` and its two sources bring them back.

- `probe.cpp` prints one line per function: a hash of the float function's results over the inputs, a hash of the double function's results rounded to float, and how many differ. Two platforms whose hashes agree return the same values over that set.
- `wrap.cpp` holds a replacement per function, switched by the bits of the environment variable `KINETRA_PROBE_MASK`. `run.sh` links it into the recorded suites through `CMAKE_CXX_STANDARD_LIBRARIES` with `-Wl,--wrap=sinf,…`, so no source changes, and prints what every recorded case gives under fifteen masks. GCC joins a sine and a cosine of one angle into glibc's `sincosf`; the probe checks that it returns what `sinf` and `cosf` return, on all 268 million inputs.
- The Windows half ran as a step of the pull request's `windows` job ([run 46429611264](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/46429611264/job/141885649234)), the Linux half in the cloud session. Eleven minutes for the job, five here.

One thing the Linux half showed before any Windows run: with `sinf` and `cosf` replaced, Linux gave for Demo's two route cases exactly the lines the Windows job had printed on 2026-11-22.

## Goals and non-goals

- Know, by measurement in CI's Windows job, which C-library functions return other values there than on glibc, and which of them move a recorded case.
- The five cases pass in CI's Windows job and on Ubuntu 24.04 with one recorded line each, and the Windows test presets exclude no case.
- No other recorded line changes: i4sim's other golden and pressure lines and Dotio's fingerprint stay as they are.
- Not a goal: the cross build's `windows` preset run from WSL, which CI does not run; its exclusion goes too, unverified ([open points](#open-points)).
- Not a goal: bitwise equality on other compilers or processors (MSVC, ARM, `-mfma`), which nothing tests.
- Not a goal: a `pow` in Kinetra. Only the camera's zoom calls it.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the measurement runs | In the pull request's own Windows job, as a temporary step that a later commit removes | CI is the only Windows this work can reach, and it runs on pull requests only |
| Remedy for `sinf`, `cosf`, `expf` | `kinetra::sin`, `cos` and `exp`: the double function rounded once, as `atan2` and `asin` already are | The probe shows the two libraries agree on every one of 268 million inputs that way. An own implementation would be code to maintain, and glibc's float results cannot be reproduced elsewhere: it picks a variant per processor |
| The five lines on Linux | Recorded once more. The roadmap leaves this to the user: the pull requests carry it out and wait for the user's word before they merge | glibc's `sinf`, `cosf` and `expf` are not correctly rounded either, so no value serves both platforms without it. Only these five lines move; they are the ones Windows excluded |
| `hypot` in `avoid_collisions` | `std::sqrt` of the sum of squares, no new function | It differs on 14% of the pairs and sits in a comparison. The parts are differences of floats over a float, so their squares neither overflow nor underflow, and a square root rounds the same everywhere. A portable `hypot` in `math.h` was written and dropped: 40 lines for one caller that does not need its range |
| Cost of the double functions | `Rotation`: one sine and cosine per body's hull, none for a zero angle | A double sine and cosine cost about three times the float pair, and Demo's dense crowd case ran 12.5% more instructions with them. Its profile showed 97% of the calls in `hull()`, four per box for one angle. One pair per hull makes the case 2% cheaper than before the change; the arithmetic is the same, so every result is |
| Where the design lives | Here, in Lab | The roadmap item, the measurement and the recorded lines are Lab's; Kinetra's pull request links this page |

## Design

**Kinetra** (`external/Kinetra`, branch `feat/same-rounding-sin-cos-exp`):

- `kinetra::sin`, `kinetra::cos` and `kinetra::exp` in `simulation/math.h`: `static_cast<float>(std::sin(static_cast<double>(x)))` and its like, with the contract of `atan2`: correctly rounded except near a midpoint between two floats, and not under `-ffast-math`, where GCC narrows them back to the float functions.
- `rotated()` and `tangent_steer` call them.
- `Rotation` keeps the cosine and sine of one angle, and `rotated(v, rotation)` turns a vector by it with the arithmetic `rotated(v, angle)` always had. `hull()`, which gives a box or polygon its corners for bounds and contacts, builds one per body where it took a sine and a cosine per corner. A zero angle takes no call: a zero is its own sine, sign included, and its cosine is one, so the same arithmetic gives the same bits.
- `avoid_collisions` takes the length of its acceleration from `std::sqrt(ax * ax + ay * ay)`.

**Lab:**

- Dotio's intercept, sway and wander direction and Demo's fleet and swarm layouts call `kinetra::sin` and `kinetra::cos`. Their results do not change a recorded line, but the rule is now one sentence: simulation logic takes `sin`, `cos`, `exp`, `atan2` and `asin` from `math.h`.
- The five lines are recorded again; both Windows test presets lose their name filter.

| Case | Before | Now, on Linux and Windows |
| --- | --- | --- |
| Demo, dense idle crowd, steering | `avoidance_limited=3047 trajectory=25eff655f7a75f9e` | `avoidance_limited=3048 trajectory=0cdbaf3c319f966b` |
| Demo, dense idle crowd, route | `avoidance_limited=722 trajectory=17080ac73d99bce9` | `avoidance_limited=722 trajectory=0a7aac9c2cebb83a` |
| Demo, streamed chunks, steering | `avoidance_limited=2623 trajectory=377eeb3999727f88` | `avoidance_limited=2623 trajectory=888426bc1732966f` |
| Demo, streamed chunks, route | `avoidance_limited=2756 trajectory=37e262315f729cfb` | `avoidance_limited=2765 trajectory=2a8136005183850f` |
| i4sim, experimental RVO profile | `distance_mm=20942.467 trajectory=88769f72d24e4d1d` | `distance_mm=20986.010 trajectory=67100ec0ef5b91bc` |

Agents, bodies, ticks, completed products, contacts and interactions stay as recorded.

## Affected areas

- Kinetra: `include/kinetra/simulation/math.h` (public header), `src/simulation/priority_steering.cpp`, `src/simulation/avoidance.cpp`, `tests/simulation_tests.cpp`, `docs/engine/math-physics.md`, `src/simulation/README.md`, `tests/README.md`.
- Lab code: `labs/dotio/src/ai/state.cpp`, `labs/dotio/src/ai/wander.cpp`, `labs/demo/src/world/scenarios.cpp`, `labs/demo/tests/crowd_characterization_tests.cpp`, `labs/i4sim/tests/golden_tests.cpp`, `CMakePresets.json`, the `external/Kinetra` pointer.
- Lab docs: [Windows](../windows.md#tests), the [README](../../README.md#tests-and-resources), Demo's and Dotio's READMEs, [performance](../performance.md), the roadmap.

## Test plan

| Goal | Scenario | Check | Level |
| --- | --- | --- | --- |
| Which functions differ | every float function the suites import, on Linux and Windows | the probe's hashes and counts, from the Windows job's log and a local run | measurement |
| Which move a case | fifteen replacement masks over the recorded suites, both platforms | the shim's lines compared per mask | measurement |
| `sin`, `cos`, `exp` are correctly rounded | per function an input where glibc 2.39's float function rounds wrong and one where Windows' does; special values; `rotated()` on the same input | new cases in Kinetra's `kinetra_behavior` suite; the glibc inputs fail with the float functions | Full (public header) |
| The five cases hold on both platforms | the five cases, no exclusion | CI's `linux` and `windows` jobs | Full |
| No other line changes | every Lab suite and Kinetra suite | `ctest` on Linux, CI on both | Full |
| `Rotation` changes no result | the same suites, with and without it; a kept rotation against its angle's own sine and cosine, zero angles and signs of zero included | the five lines and all other tests; a new case in `kinetra_behavior`, which fails when the zero angle's sine is written as `0` | Full |

## Review

The author's review of the complete diff, in both repositories:

- **The first suspect was wrong.** `hypot` is the one function the five cases reach and Dotio's fingerprint does not, so the work began by writing glibc's `hypot` out, equal to it on 100 million pairs. A plain `sqrt` in its place then changed no recorded line on Linux, which ruled it out as the cause before any Windows run; the shim and the probe followed from that.
- **A description that named the wrong caller.** The first text said priority steering calls `cos`, `sin` and `exp`. The calls are in `tangent_steer`, in the same file, which only i4sim's experimental RVO profile uses; that is why `expf` moves that one case. Design, description and the Kinetra pull request say so now. Kinetra's roadmap item *Show the neighbor behind a predicted encounter* still says no lab calls `tangent_steer`; that is left for its own change.
- **The cost showed only in instructions.** Three timed runs of Demo's scenarios spread by 10%, as wide as the effect. Callgrind gave 12.5% more instructions with the double functions and named `hull()`; a first shortcut for the zero angle alone won back 1.2 of them, the kept `Rotation` all, and 2% more.
- **Dotio's benchmark games change.** With `--seeds 1` one of the three fingerprints of `kinetra_dotio_behavior_benchmark` differs, so that game takes another course from some tick on; the recorded fingerprint of the test suite (seed 42, 30 seconds) does not. No page records a benchmark fingerprint.
- **Tests challenged.** The rounding case fails on its three glibc inputs when `sin`, `cos` and `exp` are the float functions; its Windows inputs can fail only on Windows, where Kinetra's suite does not run, so there the five lines are the check. The rotation case fails on the sign of a zero when the zero angle's sine is written as `0`.
- **Copies.** `check_copies.py` with the old wording, the function names and the five old values, then `git grep` over both repositories: the pages that still said five cases are excluded are changed (README, Windows, Demo's and Dotio's READMEs, the Dotio test's comment, the roadmap's Evolution idea); the old values remain only in dated design documents.

## Verification

Kinetra `f55a2e8` on `feat/same-rounding-sin-cos-exp`, Lab with its pointer there.

| Check | Result |
| --- | --- |
| The probe and the shim, Linux and Windows | [Problem](#problem); Windows in [run 46429611264](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/46429611264/job/141885649234) |
| Kinetra, `ctest --preset dev` | 451 of 451, no warning |
| Kinetra's new cases without the change | `sin, cos and exp return the correctly rounded float`: 3 of 6 checks fail with the float functions; `a kept rotation…`: 3 checks fail with a zero sine of `0` |
| Kinetra's CI at `f55a2e8` | `linux`, `checks` green ([#103](https://github.com/SMB-M87/Kinetra/pull/103)) |
| Lab, `ctest --preset headless` on Ubuntu 24.04 | 420 of 420, soak cases included; with the Kinetra change and the old lines exactly the five cases fail, and no other |
| Lab's CI at `a231727`, `linux` | headless 420 of 420, `ci` 533 of 533 |
| Lab's CI at `a231727`, `windows`, no case excluded | 482 of 482; the four Demo cases and the RVO case ran and passed ([run 46441193334](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/46441193334/job/141926469163)) |
| The routed build against the shim | the five lines equal the shim's with `sinf`, `cosf` and `expf` replaced, so GCC's joined `sincos` and the square root in place of `hypot` change nothing |
| `Rotation` keeps every result | Lab 420 of 420 and the same five lines with and without it |
| GCC 13.3 `-O2`, generated calls | `sin`, `cos`, `exp`, `sincos`; with `-ffast-math` `sinf`, `cosf`, `expf`, `sincosf`; with `-funsafe-math-optimizations` `sinf`, `cosf`, `sincosf` and `exp` |
| Format and docs | clang-format on the changed files, `check_docs.py` in both repositories, `check_copies.py` |

**Cost**, base against the change, medians of three runs on the cloud machine (`headless` preset, GCC 13.3):

| Workload | Before | After |
| --- | --- | --- |
| Demo's four golden scenarios, summed | 4.44 s | 4.35 s |
| i4sim motion benchmark, `--ticks 100000`, Original | 11.55 s | 11.32 s |
| The same under Reciprocal | 21.49 s | 21.55 s |
| Dotio behavior benchmark, `--seeds 1` | 26.3 s | 27.6 s; one of its three games takes another course |
| Instructions, Demo's dense steering scenario (callgrind) | 10.14 billion | 9.92; 11.41 with the double functions alone, 11.27 with only the zero angle skipped |
| Instructions, i4sim on `3840x2400`, 20,000 ticks, Original and Reciprocal | 703.0 and 1,108.9 million | 703.0 and 1,102.7 million |

Not run: the cross build's `windows` preset from WSL ([open points](#open-points)), and no other C library than glibc 2.39 and Windows' Universal C Runtime.

## Pull request

**Title:** `test(windows): the five excluded recorded cases run on Windows`

### Summary

The roadmap item *Golden tests on Windows*. Five recorded cases, four of Demo's crowd and i4sim's RVO profile, were excluded on Windows because functions of the C runtime round differently there than on glibc. A measurement in this pull request's own Windows job names them: `sinf`, `cosf` and `expf`. With Kinetra's new `sin`, `cos` and `exp` ([Kinetra#103](https://github.com/SMB-M87/Kinetra/pull/103)) both platforms give the same five lines, so the lines are recorded once more and the Windows presets exclude no case.

**The roadmap leaves the new recording to the user.** Only these five lines change; i4sim's nine other golden lines, its twenty pressure lines and Dotio's fingerprint stay. Both pull requests wait for that word before they merge.

### Changes

- **Kinetra pointer** to `feat/same-rounding-sin-cos-exp`: `kinetra::sin`, `cos` and `exp` (the double function rounded once, as `atan2` and `asin` are), used by `rotated()` and `tangent_steer`; a square root in place of `hypot` in `avoid_collisions`; `Rotation`, one sine and cosine per body's hull.
- **Lab logic**: Dotio's intercept, sway and wander direction and Demo's fleet and swarm layouts call `kinetra::sin` and `kinetra::cos`.
- **Recorded lines**: the four of `crowd_characterization_tests.cpp` and the RVO line of `golden_tests.cpp`.
- **Presets**: `windows` and `windows-native` lose their name filter.
- **Docs**: Windows tests, README, Demo's and Dotio's READMEs, performance (a measured change, hotspot 5 done), the design document, the roadmap (item removed).
- **Temporary**: a probe under `tools/windows_math_probe/` and a step of the Windows job, added in `8e358af` and removed in `83eb931`.

### Design

[Golden tests on Windows](https://github.com/SMB-M87/Kinetra-Lab/blob/ccr-d79fb786-lok928/docs/design/2026-11-30-golden-tests-on-windows.md), one document for both repositories.

What the measurement found: every math function the simulation imports differs between glibc 2.39 and Windows' C runtime (`sinf` on 2.4 million of 268 million inputs against the correctly rounded value on glibc, on 145 thousand on Windows; `hypot` on 14% of the pairs), but the double functions rounded once to float agree on every input. Of them, `sinf`, `cosf` and `expf` move the five cases: with those three replaced both platforms give the same lines, with any one left out they do not. `powf` and `hypot` reach no recorded case.

### Verification

- CI at `a231727`: `windows` 482 of 482 with no case excluded, the five among them ([run](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/46441193334/job/141926469163)); `linux` headless 420 of 420 and `ci` 533 of 533.
- The measurement itself: [run 46429611264](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/46429611264/job/141885649234) for Windows, the same script in the cloud session for Linux.
- Locally on Ubuntu 24.04: Lab 420 of 420; with the Kinetra change and the old lines exactly the five cases fail. Kinetra 451 of 451; its new cases fail without the change.
- Cost, medians of three runs: Demo's golden scenarios 4.44 to 4.35 s, i4sim's motion benchmark 11.55 to 11.32 s (Original) and 21.49 to 21.55 s (Reciprocal), Dotio's benchmark 26.3 to 27.6 s with one game on another course. Demo's dense scenario runs 2% fewer instructions than before; with the double functions alone it ran 12.5% more.
- clang-format, `check_docs.py`, `check_copies.py`.
- Not run: the cross build's `windows` preset from WSL, whose exclusion goes too.

### Review notes

The author's review is in the design document. In short: `hypot`, the first suspect, was ruled out on Linux before any Windows run; the first text named priority steering where `tangent_steer` holds the calls; the cost showed in instruction counts, not in timings, and `hull()` was where it sat.

### Dependencies and merge order

[Kinetra#103](https://github.com/SMB-M87/Kinetra/pull/103) merges first, with a merge commit; then this one, with its pointer at the Kinetra branch commit it was verified with. Kinetra's `lab-pointer` workflow then records the merge commit.

### Follow-up

Open points, no new roadmap item: the first run of the cross build's tests from WSL; a third C library is not measured. Kinetra's roadmap item *Show the neighbor behind a predicted encounter* says no lab calls `tangent_steer`, which i4sim's RVO profile does.

## Open points

- The cross build's `windows` preset, run from WSL on a Windows desktop, lost its exclusion too, and nothing ran it: CI builds natively with MSYS2, and this work had no Windows desktop. Its executables import the same C runtime, so the five cases should pass there; the first run from WSL tells.
- `kinetra::atan2`, `asin`, `sin`, `cos` and `exp` are correctly rounded "except in rare double-rounding cases". The probe found none in 268 million inputs per function, on two libraries. A third C library (musl, macOS, MSVC's) is not measured.
