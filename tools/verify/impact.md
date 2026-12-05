# Verification by impact: Lab's table

Which build targets and CTest cases a changed path calls for, by area. [verify_impact.py](verify_impact.py) reads this table, and [Verification in Lab](../../.agents/README.md#verification-in-lab) holds the levels and rules that it fills in. Run `python3 tools/verify/verify_impact.py` to see the selection for the current branch ([tool](README.md)).

## Table of contents

- [Table](#table)
- [Reading the table](#reading-the-table)
- [Changing the table](#changing-the-table)

[Tool](README.md) · [Agent rules](../../.agents/README.md#verification-in-lab) · [Kinetra testing](../../external/Kinetra/docs/testing.md#verification-levels)

## Table

| Area | Paths | Level | Preset | Targets | CTest regex | Note |
| --- | --- | --- | --- | --- | --- | --- |
| i4sim | `labs/i4sim/**` `!labs/i4sim/**/presentation/**` `!labs/i4sim/src/main.cpp` `!labs/i4sim/tests/presentation_tests.cpp` | Targeted | dev | `kinetra_i4sim_tests kinetra_i4sim_golden_tests kinetra_i4sim_pressure_tests kinetra_i4sim_metamorphic_tests kinetra_i4sim_contact_tests kinetra_i4sim_controller_tests kinetra_i4sim kinetra_i4sim_motion_benchmark kinetra_i4sim_bench_adapter_tests kinetra_bench kinetra_bench_tests` | `^kinetra_(i4sim\|bench)` | Logic: `simulation/`, `blueprint/`, `controller` and `control/`, and the blueprints, which the build copies; `kinetra_bench` runs i4sim's experiments through its adapter |
| i4sim | `labs/i4sim/**/presentation/**` `labs/i4sim/src/main.cpp` `labs/i4sim/tests/presentation_tests.cpp` | Full | graphics | `kinetra_i4sim_presentation_tests kinetra_i4sim` | `kinetra_i4sim_graphics\|kinetra_smoke:i4sim` | Presentation and `main.cpp` |
| i4sim | `labs/i4sim/src/blueprint/**` `labs/i4sim/include/i4sim/blueprint/**` `labs/i4sim/tests/blueprint_fuzz.cpp` `labs/i4sim/tests/fuzz/**` | Targeted | fuzz | `kinetra_i4sim_blueprint_fuzz` | `^kinetra_i4sim_blueprint_fuzz:` | The loaders' fuzz target and its 20-second smoke run; needs Clang with libFuzzer, so it runs only with `--fuzz` ([fuzzing](../../labs/i4sim/tests/README.md#blueprint-fuzzing)) |
| i4sim | `labs/i4sim/src/main.cpp` | Full | dev | `kinetra_i4sim` | `^kinetra_i4sim_arguments:` | The command-line checks of `main.cpp`, which need no window |
| demo | `labs/demo/**` `!labs/demo/**/presentation/**` `!labs/demo/src/main.cpp` `!labs/demo/tests/presentation_tests.cpp` | Targeted | dev | `kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests kinetra_demo_metamorphic_tests kinetra_demo_bench_adapter_tests kinetra_bench kinetra_demo` | `^kinetra_demo(:\|_terrain\|_crowd\|_characterization\|_passing\|_metamorphic:\|_bench_adapter:\|_bench_smoke$\|_inspector_trace)` | Logic: `application`, `debug/`, `frame/`, `world/`, `input/`; the experiments' adapter and smoke run through `kinetra_bench`; the inspector traces run `kinetra_demo` against the logic's snapshots |
| demo | `labs/demo/**/presentation/**` `labs/demo/src/main.cpp` `labs/demo/tests/presentation_tests.cpp` | Full | graphics | `kinetra_demo_presentation_tests kinetra_demo` | `kinetra_demo_graphics\|kinetra_smoke:demo` | Presentation and `main.cpp` |
| demo | `labs/demo/src/main.cpp` | Full | dev | `kinetra_demo` | `^kinetra_demo_arguments:` | The command-line checks of `main.cpp`, which need no window |
| dotio | `labs/dotio/**` `!labs/dotio/**/presentation/**` `!labs/dotio/src/main.cpp` `!labs/dotio/tests/presentation_tests.cpp` | Targeted | dev | `kinetra_dotio_tests kinetra_dotio_metamorphic_tests kinetra_dotio_bench_adapter_tests kinetra_dotio_cornered_benchmark kinetra_dotio_strength_speed kinetra_bench kinetra_dotio` | `^kinetra_dotio(:\|_metamorphic:\|_bench_adapter:\|_bench_smoke$\|_cornered_smoke$\|_inspector_trace)` | Logic: everything outside `presentation/`; the experiments' adapter and smoke run through `kinetra_bench`, the cornered enemy, and the inspector traces, which run `kinetra_dotio` against the logic's snapshots. The soak experiment, the standard experiment against its recording (label `soak`, a minute in Debug) and the pursuit search's speed floor (label `soak`, a timing that skips without optimization) are left out; CI runs them, and the README's commands run them in Release |
| dotio | `labs/dotio/**/presentation/**` `labs/dotio/src/main.cpp` `labs/dotio/tests/presentation_tests.cpp` | Full | graphics | `kinetra_dotio_presentation_tests kinetra_dotio` | `kinetra_dotio_graphics\|kinetra_smoke:dotio` | Presentation and `main.cpp` |
| dotio | `labs/dotio/src/main.cpp` | Full | dev | `kinetra_dotio` | `^kinetra_dotio_arguments:` | The command-line checks of `main.cpp`, which need no window |
| evo | `labs/evo/**` `!labs/evo/**/presentation/**` `!labs/evo/src/main.cpp` `!labs/evo/tests/presentation_tests.cpp` | Targeted | dev | `kinetra_evo_tests kinetra_evo` | `^kinetra_evo` | Its school runs Demo's and Dotio's logic, so CI's gate also runs these cases on a change to either |
| evo | `labs/evo/**/presentation/**` `labs/evo/src/main.cpp` `labs/evo/tests/presentation_tests.cpp` | Full | graphics | `kinetra_evo_presentation_tests kinetra_evo` | `kinetra_evo_graphics\|kinetra_smoke:evo` | Presentation and `main.cpp` |
| evo | `labs/evo/src/main.cpp` | Full | dev | `kinetra_evo` | `^kinetra_evo_(arguments:\|generations$)` | The command-line checks of `main.cpp` and its run that stores and loads generations, which need no window |
| shared | `labs/shared/**` `labs/CMakeLists.txt` | Targeted | dev | `kinetra_lab_tests` | `^kinetra_lab:` | |
| shared | `labs/shared/tests/inspector_trace.cmake` `labs/shared/include/kinetra_lab/inspector*.h` | Targeted | dev | `kinetra_demo kinetra_demo_tests kinetra_dotio kinetra_dotio_tests kinetra_i4sim kinetra_i4sim_tests` | `_inspector_trace` | The inspector trace check and format, which every lab's trace uses |
| launcher | `launcher/include/launcher/applications.h` `launcher/src/applications.cpp` | Targeted | dev | `kinetra_menu_tests` | `^kinetra_menu:` | The registrations |
| launcher | `launcher/**` `!launcher/include/launcher/applications.h` `!launcher/src/applications.cpp` | Full | graphics | `kinetra_runtime_tests kinetra` | `kinetra_graphics\|kinetra_smoke:launcher` | The launcher loop, its previews and `main.cpp` |
| launcher | `launcher/**` `!launcher/include/launcher/applications.h` `!launcher/src/applications.cpp` | Full | dev | `kinetra` | `^kinetra_launcher:` | The command-line checks of `main.cpp` (`--seed`), which need no window |
| capture | `tools/capture/**` | Targeted | dev | `kinetra_capture_tests kinetra_capture` | `^kinetra_capture` | |
| capture | `tools/capture/**` | Targeted | graphics | `kinetra_capture` | `kinetra_capture_smoke` | The smoke test, as quick feedback; CI also runs it |
| capture | `README.md` `docs/media/**` `external/Kinetra/README.md` `external/Kinetra/docs/media/**` | Full | dev | `kinetra_capture_tests` | `^kinetra_capture:` | `kinetra_capture_tests` reads them, Kinetra's through a pointer move, so CI builds in full |
| bench | `tools/bench/**` | Targeted | dev | `kinetra_bench kinetra_bench_tests kinetra_i4sim_bench_adapter_tests kinetra_dotio_bench_adapter_tests kinetra_demo_bench_adapter_tests` | `^kinetra_(bench\|i4sim_bench_adapter\|dotio_bench_adapter:\|dotio_bench_smoke$\|demo_bench_adapter:\|demo_bench_smoke$)` | The harness and its adapters, without Dotio's soak experiment; a change to `run` also runs the standard experiment against its recording ([experiments](../../labs/i4sim/tests/README.md#experiments)) |
| verify | `tools/verify/**` `tools/verify/impact.md` `tools/release/needs_build.sh` | Targeted | dev | | `^kinetra_verify_impact$` | This tool, its table and the patterns it reads |
| math | `tools/math_check/**` | Targeted | dev | | `^kinetra_math_check$` | The mathematics check, its allowlist and its tests; CI's `changes` job runs the check on every pull request |
| tidy | `tools/tidy/**` `.clang-tidy` | Targeted | dev | | `^kinetra_tidy_changed$` | The clang-tidy runner and its tests; a change to `.clang-tidy` also runs `tools/tidy/tidy_changed.py --all` ([tool](../tidy/README.md)) |
| coverage | `tools/coverage/**` | Targeted | dev | | `^kinetra_coverage_report$` | The coverage report and its tests; CI's `coverage` entry, on `main`, runs the `coverage` preset and the report ([tool](../coverage/README.md)) |
| cloud | `tools/cloud_setup.sh` `tools/tests/check_cloud_setup.sh` | Targeted | dev | | `^kinetra_lab_cloud_setup$` | Lab's cloud setup and its check, which runs it in a scratch copy |
| build | `CMakeLists.txt` `**/CMakeLists.txt` `**/*.cmake` `CMakePresets.json` `tools/build.sh` | Full | dev | | | CMake: also the targets of the area whose CMake changed; CI builds everything |
| kinetra | `external/Kinetra` | Full | dev | | | Plus Kinetra's own checks; a range of only build-free paths is Docs |
| release | `tools/release/**` `.github/workflows/release.yml` | Docs | dev | | | Plus the local cross build and `package_windows.sh` from the [release tool](../release/README.md#build-the-zip-locally); the workflow itself runs only after a merge on `main` or a tag |
| windows | `cmake/toolchains/**` `cmake/WindowsDependencies.cmake` | Full | dev | | | CI's `windows` job builds and tests natively with GCC and Clang; a change to the WSL cross build also needs `cmake --workflow --preset windows` from WSL ([Windows](../../docs/windows.md)) |
| ci | `.github/**` `!.github/workflows/release.yml` | Full | dev | | | Kinetra's [continuous integration](../../external/Kinetra/docs/testing.md#continuous-integration) |

## Reading the table

- **Paths** are globs in backticks, relative to the repository root. `*` matches within one directory, `**` across directories, and a glob that starts with `!` excludes. A row applies to a path when one of its plain globs matches and none of its exclusions does. Every row that applies counts: its level, and its targets and regex in its preset.
- **Before the rows**, a path that [needs_build.sh](../release/needs_build.sh) counts as build-free (Markdown, `docs/`, `.agents/`, except `README.md`, `docs/media/` and `labs/i4sim/blueprints/`) is the Docs level and takes no row, unless a row names that exact path, as the `verify` row does for this page. A path that neither is build-free nor has a row is Full, and the tool names it.
- **The level** of the change is the highest of its paths. Rows of more than one area, at the Targeted level or above, make it Full, as Kinetra's rule for more than one module says ([verify skill](../../external/Kinetra/.agents/skills/verify/SKILL.md)).
- **Preset** `dev` rows build and test in `dev` (or the preset given with `--preset`, such as `release` for a quick run); `graphics` rows build in `graphics`, and their tests run only with `--graphics`, as optional quick feedback; `fuzz` rows configure, build and test in `fuzz` only with `--fuzz`, as they need Clang with libFuzzer.
- **The `external/Kinetra` pointer** is Docs when every path of its Kinetra range is build-free by `needs_build.sh`'s Kinetra patterns. Otherwise it is Full, and each Kinetra path takes the rows of Kinetra's table at `external/Kinetra/tools/verify/impact.md`, in this format with paths relative to Kinetra's root; those run in the Kinetra checkout with its own presets.
- **Not by path:** `#ifdef _WIN32` code in any file is the Windows row's case, and a change to the Windows presets in `CMakePresets.json` is too; the tool cannot see either, so judge them by hand.

## Changing the table

Add a row when a new suite, executable or area appears, in the same commit. The `kinetra_verify_impact` CTest case checks that every target is declared in CMake, that every Lab executable and suite is named by a row, that every regex selects a test of a built suite, that every test a built tree registers is selected by a row (except the `soak` label), and that this page parses. This page is Markdown, so a pull request that changes only it skips CI's build and that check: run `ctest --preset dev -R '^kinetra_verify_impact$'` before pushing, which the tool's own `verify` row selects.
