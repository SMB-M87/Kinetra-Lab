# Launcher `--seed`

Status: implemented · Branch: `feat/launcher-seed` · Related: [launcher](../../launcher/README.md), roadmap item *Launcher `--seed`*

The bundled launcher `kinetra` takes `--seed N`, so the world seed it printed for a run can be given back, as `kinetra_dotio --seed` and `kinetra_i4sim --seed` allow.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

`launcher/src/main.cpp` always drew the world seed from `std::random_device` and printed it (`World seed: N`), but accepted no option to start with that seed again, so a launcher run that showed a problem could not be started from the same world. `kinetra_dotio` (`labs/dotio/src/main.cpp:51`) and `kinetra_i4sim` (`labs/i4sim/src/main.cpp:51`) take `--seed`. The launcher's graphics smoke runs vary their world for the same reason ([graphics tests in CI](2026-11-22-graphics-tests-in-ci.md#decisions), row *Seeds*).

## Goals and non-goals

Goals:

- `kinetra --seed N`, with `N` in 0..4294967295, makes `N` the world seed of every session the run starts, Demo, Dotio and i4sim, from the menu or `--variant`, and prints it as before.
- A seed that is not plain decimal digits in that range stops `kinetra` with `Kinetra: Invalid seed` and exit code 1, before a window opens.
- The launcher's `--variant` smoke runs pass `--seed 42`, as the Dotio and i4sim smoke runs do.

Non-goals:

- Replaying a run's input or frame timing. The seed fixes the world; a session played with other input or other frame steps still diverges.
- `kinetra_demo --seed` already exists; `kinetra::run_launcher` and Kinetra are unchanged.
- The capture tool creates sessions through the registrations with its own seed 42, not through `kinetra`, so no capture or tour frame changes.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Range and format | Decimal 0..4294967295, the range of `kinetra_dotio --seed` and `kinetra_i4sim --seed`; a leading minus, trailing characters and values outside the range are rejected | The seed is a `std::uint32_t`; `std::stoull` alone would wrap `-1` |
| Without `--seed` | A random seed, as before | The launcher's existing behavior; the printed line names it |
| Where the option lives | `launcher/src/main.cpp`, into the existing `launcher::Options::seed` | The seed already reaches every factory through `Options`; no Kinetra change |

## Design

`main` parses `--seed` with `seed_argument`, which throws `std::invalid_argument("Invalid seed")` for anything but decimal digits in range. After the arguments, `options.seed` takes the given seed or a random one; the line `World seed: N` follows. Since `applications(options)` captures `options` in each factory, every session the run starts, also after returning to the menu, gets that seed.

## Affected areas

- `launcher/src/main.cpp`: `--seed`, `seed_argument`, the usage text.
- `launcher/CMakeLists.txt`: the window-free `kinetra_launcher:seed-*` tests, `kinetra_smoke:launcher-seed`, and `--seed 42` on the three `--variant` smoke runs.
- `launcher/README.md`: arguments, how it works, tests, open points; the root `README.md` list of smoke runs; one sentence on the launcher seed in `labs/dotio/README.md`. `docs/roadmap.md`: the item is removed.

## Test plan

| Scenario | Check |
| --- | --- |
| A given seed is the run's world seed, at the upper end of the range | `kinetra_smoke:launcher-seed` (`--variant dotio --seed 4294967295`) passes only when the output has `World seed: 4294967295` followed by `120 frames` |
| Invalid seeds stop before a window opens | `kinetra_launcher:seed-negative` (`-1`), `seed-too-large` (`4294967296`), `seed-text` (`abc`), `seed-trailing` (`42x`), each requiring `Kinetra: Invalid seed`; window-free, so they run in `dev` |
| The existing launcher runs keep working with a seed | `kinetra_smoke:launcher-demo`, `launcher-dotio`, `launcher-i4sim` with `--seed 42` |

Level: Full (`main.cpp` and launcher CMake).

## Review

- `std::stoull("-1")` returns the largest value instead of failing; without the minus check, `-1` would only be rejected because it exceeds the range, and `-0` would be accepted. The check rejects every leading minus.
- `PASS_REGULAR_EXPRESSION` makes CTest ignore the exit code. The invalid-seed message is printed only in `main`'s error path, which returns `EXIT_FAILURE`; the seed smoke run requires `120 frames`, which is printed only after `run_launcher` returns.

## Verification

- Before the change the `kinetra_launcher:seed-*` cases fail: `kinetra --seed abc` printed the usage line, not `Invalid seed`. After it `./build-dev/kinetra --seed abc` prints `Kinetra: Invalid seed` and exits with 1.
- `cmake --build --preset dev --target kinetra kinetra_menu_tests` and `ctest --preset dev -R '^kinetra_(launcher|menu):'`: 13 of 13 passed.
- `cmake --build --preset graphics --target kinetra` and, under Xvfb with software OpenGL, `ctest --preset graphics -R '^kinetra_(smoke:launcher|launcher:)'`: 9 of 9 passed; the seed run printed `World seed: 4294967295` and `120 frames`.
- Two runs of `kinetra --variant dotio --seed 7 --frames 5` both printed `World seed: 7`.
- `cmake --build --preset dev --target kinetra_capture_tests` and `ctest --preset dev -R '^kinetra_capture'`, since the root `README.md` changed: 36 of 36 passed.
- `python3 external/Kinetra/tools/check_docs.py`: all links resolve. `check_copies.py` with the terms `no \`--seed\``, `random world seed`, `Launcher \`--seed\`` and `launcher open points`: the remaining hits are the new text, `labs/dotio/README.md`'s seed sentence, updated, and its unrelated line on the executables' seeds; `git grep -n -i` for the launcher's seed and smoke names found the root `README.md` list, updated.
- Full level: the pull request's CI.

## Pull request

Title: `feat(launcher): accept --seed to start a run from a printed world seed`

Summary: the bundled launcher takes `--seed 0..4294967295`; every session of the run uses it, and invalid seeds stop before a window opens. Changes, verification and review as in this document. No Kinetra change, no pointer move, no media change. Dependencies: none; merges independently of the other open Lab pull requests.
