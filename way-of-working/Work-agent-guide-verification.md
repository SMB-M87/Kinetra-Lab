# Running Lab's checks by hand

One command picks the checks for a change, and most of the time you need nothing else. This page is for the other times: when you want to run one test by hand, reproduce something that failed in CI, or find out what a failed run left behind.

## Table of contents

- [Picking tests by hand](#picking-tests-by-hand)
- [Labels](#labels)
- [The quick selection](#the-quick-selection)
- [Tests that draw](#tests-that-draw)
- [Sanitizers, coverage and clang-tidy](#sanitizers-coverage-and-clang-tidy)
- [What CI runs](#what-ci-runs)
- [Evidence of a failed test](#evidence-of-a-failed-test)
- [Warnings](#warnings)
- [Writing tests](#writing-tests)
- [A cloud session sets itself up](#a-cloud-session-sets-itself-up)

[Agent guide](Work-agent-guide) · [Way of working](Work) · [Documentation index](Home)

## Picking tests by hand

Every test is registered as `<suite>:<case>`, so you select a suite by the beginning of its name:

```sh
ctest --preset dev-fast -R '^kinetra_dotio:'
ctest --preset release -R '^kinetra_dotio:'
ctest --test-dir build-release -LE '^(graphics|soak)$'
```

`dev-fast` is the `dev` preset without the tests that draw, the `soak` and `slow` ones and the release shots. `dev-quick` is [smaller still](#the-quick-selection). For a quick run of i4sim's large factories use `release`. The suites are listed on the test pages of [Demo](Demo-tests), [Dotio](Dotio-tests), [i4sim](I4sim-tests), [Evo](Evo-tests) and the [launcher](Launcher-code#tests).

One trap: do not add `-LE` to a preset that already excludes something, such as `dev` or `release`. The preset's own exclusion wins, and the tests you meant to skip run anyway.

`tools/build.sh` builds and tests Kinetra and Lab from any folder. With the MinGW-w64 cross compiler, Ninja and ccache installed it also builds the Windows programs, without testing them. Do not copy build output between machines.

## Labels

| Label | Meaning | Runs in a pull request |
| --- | --- | --- |
| `soak` | A very long run: one that looks for slow drift, or a tournament between strong opponents | No, on `main` |
| `slow` | Tens of seconds in Release | No, on `main` |
| `graphics` | Needs OpenGL | Yes |
| `long` | Two seconds or more on CI's machine | Yes; only `dev-quick` leaves it out |
| `gate` | Replays recorded runs and adds nothing to coverage; stands beside `unit` | Yes; `coverage` leaves it out, as it does Evo's suites, and so does `dev-quick` |
| `release-shot` | Checks a scene chosen for a release | No CI run has it; the release shoot does |
| `fuzz` | A short run of a fuzzer | No, on `main` |

Give a test the label `slow` when it takes tens of seconds in Release. Keep `soak` for a test of many minutes whose code a shorter test also reaches: the sanitizers leave it out, while `long` and `slow` tests still run there. Never give it to a test that runs under the sanitizers today. Split a very long test into several cases, since CI can [divide the tests over machines](Work-ci-jobs#linux) but not a single test.

## The quick selection

Every change to Kinetra is tried on Lab before it merges ([the Lab check](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow-lab#the-lab-check)). All of `dev-fast` would take 17 to 20 minutes there, so that check runs `ctest --preset dev-quick`: `dev-fast` without the labels `long` and `gate`. The whole selection should stay within about two minutes on CI's machine. So label a new test `long` when it takes about two seconds or more *there*; a cloud session is almost twice as fast.

- **A whole suite or a single CTest test:** put `long` in its `LABELS` in `CMakeLists.txt`.
- **One case in a mixed suite:** write `* doctest::test_suite("long")` after the case's name. The suite needs one line `kinetra_lab_label_long(<executable> <prefix> --test-suite=long)` in `CMakeLists.txt`.
- **Whole source files of a suite:** give that function `--source-file=<patterns>` instead, as Evo does.

The function asks the built suite which cases the filter selects. A filter that selects none fails the build.

## Tests that draw

`KINETRA_TEST_GRAPHICS=ON` adds the tests that need a real OpenGL context, and a *smoke run* of every program with a window: `kinetra_smoke:<name>` starts it with `--data memory --frames 120` and passes when it ends with 0.

```sh
cmake --workflow --preset graphics
ctest --preset graphics -R '^kinetra_smoke:'
```

The `graphics` and `ci` presets switch this on and draw in software, without a screen, so CI can do it on every pull request. Whether that works on your machine depends on SDL and Mesa; a desktop or Xvfb works too. Software drawing says nothing about how a lab feels or how fast it is.

The opposite is `headless`: no launcher and no programs with a window. It also has Lab's warnings on, so that code which only this build compiles is checked too.

## Sanitizers, coverage and clang-tidy

```sh
cmake --preset asan && cmake --build --preset asan && ctest --preset asan -LE 'soak|release-shot' -j 4
cmake --workflow --preset coverage && python3 tools/coverage/coverage_report.py --gcovr <gcovr>
cmake --preset tidy && python3 tools/tidy/tidy_changed.py --base origin/main
cmake --workflow --preset fuzz
```

The first looks for errors in memory and undefined behavior in the code without a window. The third checks only the C++ files you changed, and any finding fails; the `tidy` preset itself builds nothing. The last feeds i4sim's blueprint loaders with broken files. It needs Clang; other compilers skip it with a warning.

## What CI runs

A pull request into `main` has to pass its *gate*: the build and the tests on Ubuntu, clang-tidy on the changed files, and the Windows build with two compilers. The gate also runs a cheap part of each lab's standard experiment against its recording.

A push to `main` adds the sanitizers, the fuzzer, the coverage report, the experiments for the history, and the `soak` and `slow` tests. A failure there turns `main` red and is fixed in the next pull request; only the experiments never do.

When nothing changed that a build or a test reads, only the documentation check runs. Issue forms count as documentation; the rest of `.github/` does not. Some documents *are* read by tests and therefore build in full: `README.md`, `docs/media/`, `labs/i4sim/blueprints/`, `labs/evo/docs/ui-study.md`, and Kinetra's `README.md` and `docs/media/` when the pointer moves. `verify_impact.py` uses the same patterns.

A pull request into `integration/*`, a [step of a merge train](Work-ci-gate#a-step-of-a-merge-train), is never built by CI. Your local run is then the only evidence: write its commands and results under *Verification*.

[Continuous integration](Work-ci) explains each step.

## Evidence of a failed test

A test that failed in CI cannot be watched, so it leaves files. When a job fails, a folder `failure-evidence-linux` or `failure-evidence-windows-<system>` can be downloaded from the run for 14 days. It holds what the failed tests left, such as a seed and the last log records, and the logs of the smoke runs, also of those that passed.

To give a test of your own such evidence, declare a `kinetra::testing::FailureArtifacts` after its log ring and link `Kinetra::TestArtifacts` ([Kinetra's workbench](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench)). If its run writes a log file, hand that to `copy()`. A smoke run gets its log by being registered with `kinetra_lab_add_smoke`, or with `kinetra_lab_smoke_log()` beside `add_test`. Smoke runs that go through a CMake script, such as `launcher-restart`, keep their own folder and leave no log here.

All this happens only when `KINETRA_ARTIFACTS` names a folder before the first configure, as CI does. On your own machine nothing is written.

## Warnings

A warning in Lab's code stops the build, so that it is repaired where it arises. `KINETRA_LAB_WARNINGS` does this: it compiles every Lab target with the shared set of warnings, each one an error. It is on in `dev`, `headless`, `graphics`, `ci` and the presets for Windows and the web. For a local look, `-DKINETRA_LAB_WARNING_FREE_AS_ERRORS=OFF` only reports them.

The tests that draw are not compiled by `dev`, so build them with `graphics` before you push a change to them. That preset compiles with the same settings as `ci`, in which a warning in the engine is an error too; only ccache is extra.

A new folder with targets needs its own line in the root `CMakeLists.txt`: `kinetra_directory_warnings(<directory> ${lab_warning_mode})`.

## Writing tests

Kinetra's [rules for tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#rules-for-tests) hold in Lab. Two of them matter here most: every `Input` comes from a `kinetra::SyntheticInput`, and a click on a row takes its point from the panel (`row_point`, `screen_point`). CI checks these folders for it, and you do the same after a change to them:

```sh
python3 external/Kinetra/tools/check_test_input.py launcher/tests labs/demo/tests labs/dotio/tests \
    labs/i4sim/tests labs/reversi/tests labs/skatepark/tests labs/shared/tests tools/capture
```

## A cloud session sets itself up

At its start a cloud session runs [tools/cloud_setup.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/cloud_setup.sh), which loads the submodule when it is empty and installs the packages of the [quick start](Project-overview#quick-start) and CI's clang-format. Then [tools/agent_maps.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/agent_maps.sh) writes the maps of both repositories, which are not committed. The permission rules in [.claude/settings.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.claude/settings.json) let a session attach Kinetra with push access and post an agent's review without a prompt, so a review of a change across both reaches both.
