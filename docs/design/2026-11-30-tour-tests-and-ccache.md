# The tour's tests out, ccache kept between CI runs

Status: implemented · Branch: `ccr-b135d2aa-thqle5` in Kinetra-Lab and Kinetra · Related: [roadmap item](../roadmap.md#now), [decisions of 2026-11-30](https://github.com/SMB-M87/Kinetra-Lab/pull/227)

The first pull request of the *Lean process and documentation reset*. The tour video loses its checks and only has to compile, as the user decided on 2026-11-30, and CI in both repositories keeps its compiled objects between runs, so a pull request no longer compiles everything from scratch.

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
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

- **The tour carries tests for one video.** `kinetra_capture_smoke` (`tools/capture/tests/smoke.cmake:55`) plays eight seconds of the tour with `--tour-check 480` and requires "tour verified Demo Terrain"; `require_demo_terrain` (`tools/capture/src/tour/tour_script.cpp:499`) and its window-free case in `capture_tests.cpp` exist only for that check. On 2026-11-30 the user decided that the tour stays and only has to compile ([decisions](https://github.com/SMB-M87/Kinetra-Lab/pull/227)).
- **CI compiles everything on every run.** Lab's Linux job installs ccache and its `headless` preset uses it, but the cache starts empty in every container; the `ci` and `windows-native` presets do not use ccache at all, and the Windows jobs do not install it. Lab's CI takes 8 to 11 minutes, Kinetra's Windows jobs about five. Kinetra's CI is the same, without the Lab applications.
- **A pull request cannot share its cache.** CI runs only on `pull_request`. GitHub lets a run restore caches of its own ref and of the default branch, so a cache saved by one pull request is never seen by the next one.

## Goals and non-goals

- Goal: no test plays the tour, and `--tour-check` is gone from the tool and the smoke test; `--tour` and `--tour-format` still work, and the tour still compiles in every build with the capture tool.
- Goal: every compile of CI's Linux and Windows jobs in both repositories goes through ccache, restored from the newest cache of `main`.
- Goal: a run on `main` after each merge saves that cache.
- Non-goal: the tour's code itself, its split and `kinetra::launcher_frame()`, which the decisions already dropped from the refactor program.
- Non-goal: the release workflow, which runs on tags and on pushes to `main` that change the zip; its cross build keeps its own uncached ccache.
- Non-goal: the other steps of the reset (agent pages, wiki workflow, one roadmap).

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Who saves the cache | Only a run on `main`; every run restores the newest of `main` | A pull request's cache is visible to that pull request only, and many of them would evict `main`'s from the repository's 10 GB |
| How `main` gets a run | CI also runs on a push to `main`, with the same `changes` decision between the commit before the push and the pushed one | One workflow, the same jobs and keys, and the merge commit gets checked. Both repositories are public, so the extra runs cost no minutes |
| Where ccache is switched on | `CMAKE_C_COMPILER_LAUNCHER` and `CMAKE_CXX_COMPILER_LAUNCHER` in the jobs' environment, not in the `ci` preset | The `ci` and `windows-native` presets stay usable on a machine without ccache; CMake reads these variables on the first configure of every build directory |
| Cache directory | `.cache/ccache` in the workspace | Both `.gitignore` files ignore `.cache/` already, and a relative path works for `actions/cache` inside the Linux container, where the `github.workspace` context names the host's path |
| How ccache recognizes a compiler | `CCACHE_COMPILERCHECK=content` | Each run installs the compiler again; its content, not its time stamp, says whether it changed |
| Cache size | `CCACHE_MAXSIZE=100M` per job | Lab's `headless` and `ci` builds together take 20 MB compressed (measured below); 100 MB keeps about five generations, and a cache that small restores in seconds |
| `--tour-check` | Removed from the tool, not only from the smoke test | It existed only for the smoke test. An unknown option such as `--tour-check` now stops the tool with "Unknown option", instead of being read as an output directory |
| Review lessons that ask for a tour run | Narrowed to the clip and screenshot scripts | The user decided that nothing has to play the tour; the lessons still hold for the scripts that CI and the media guide run |

## Design

```mermaid
flowchart LR
    M[push to main] --> R1[restore newest ccache-*] --> B1[build and test] --> S[save ccache-*-run]
    P[pull request] --> R2[restore newest ccache-* of main] --> B2[build and test]
    S -. read by .-> R2
```

*Takeaway:* only `main` writes the cache, and every run reads the newest one.

- Each job restores `.cache/ccache` with `actions/cache/restore@v5` under the key `ccache-linux-<run>-<attempt>` or `ccache-windows-<msystem>-<run>-<attempt>`, falling back to the newest key with that prefix. A run on `main` saves under its own key with `actions/cache/save@v5`, also after a failed step, so a failing test does not throw the compiled objects away.
- A step writes `CCACHE_DIR` into `GITHUB_ENV`: inside the Linux container from `$GITHUB_WORKSPACE`, on Windows as a Windows path with slashes (`cygpath -m`), since MSYS2's ccache is a native program. It zeroes the statistics, and a step after the builds prints them, so every log shows the hit rate.
- The Windows jobs install `<prefix>-ccache` with the toolchain.
- `kinetra_capture --tour` no longer has a mode without output: `write_tour` always writes to a file or standard output, and `play_tour(Tour &)` takes no callback.

## Affected areas

- Kinetra: `.github/workflows/ci.yml`; `docs/testing.md` (continuous integration); `docs/roadmap.md`.
- Kinetra-Lab: `.github/workflows/ci.yml`; `tools/capture/src/main.cpp`, `src/tour/tour_script.cpp`, `include/capture/tour/tour.h`, `tests/capture_tests.cpp`, `tests/smoke.cmake`, `CMakeLists.txt`, `README.md`; `docs/review-lessons.md`; `docs/windows.md` (continuous integration); `docs/roadmap.md`; this document and the design index.

## Test plan

| Goal | Check | Level |
| --- | --- | --- |
| The tour compiles and `--tour` writes frames | Build `kinetra_capture`; `kinetra_capture --tour /dev/null 60` | Targeted |
| `--tour-check` is gone and named as unknown | `kinetra_capture --tour-check 5` stops with "Unknown option" | Targeted |
| The smoke test passes without the tour | `ctest -R kinetra_capture` in `build-ci` | Targeted |
| Every compile goes through ccache | `CMAKE_CXX_COMPILER_LAUNCHER` in `build-ci/CMakeCache.txt` with the environment set; the statistics step of each CI job | Targeted, Full |
| A warm cache saves the compile time | A second `ci` build in a fresh directory with the cache of the first | Targeted |
| The workflows are valid | `actionlint` on both; the pull requests' CI on Linux and both Windows toolchains | Full |
| `main` saves and pull requests restore | The run on `main` after the merge, and the next pull request's statistics step | After the merge |

## Review

The author's review of the whole diff in both repositories:

- `kinetra_capture --tour-check 5` first said "Unknown scene '5'", since the tool read the removed option as an output directory. Fixed: an argument that starts with `--` and is no known option stops the tool with "Unknown option".
- The comments that named the start check (the test file's header, `tools/capture/CMakeLists.txt`, `smoke.cmake`) and the README's rows, pitfalls and open point were rewritten; two review lessons that asked for a tour run were narrowed to the clip and screenshot scripts.
- In the Linux container the `github.workspace` context names the host's path, so `CCACHE_DIR` comes from `$GITHUB_WORKSPACE` in a step, and `actions/cache` gets a relative path.
- The save step runs after a failed build or test too (`!cancelled()`), so a red run on `main` still keeps what it compiled; a cancelled one saves nothing.
- Kinetra#112's first CI run warned in every job that `actions/cache@v4` targets the deprecated Node.js 20. Both repositories use `@v5`, which runs on Node.js 24; Kinetra's second run was green without the warning.
- Checked and left: the concurrency group cancels an older run on `main` when a newer merge arrives, which costs nothing, since the newer run saves the newer cache.

## Verification

Local runs in a cloud session with 4 cores, GCC 13 and software Mesa.

| Check | Result |
| --- | --- |
| `cmake --preset headless`, `cmake --build --preset headless`, `cmake --preset ci`, `cmake --build --preset ci` with the CI environment | Built without warnings; `CMAKE_CXX_COMPILER_LAUNCHER:STRING=ccache` in `build-ci/CMakeCache.txt`; 236 of 236 calls cacheable; cache 20 MB |
| `ctest --test-dir build-ci -R kinetra_capture` | 37 of 37 passed, `kinetra_capture_smoke` in 22 s |
| `kinetra_capture --tour /dev/null 60`; `--tour-check 5`; `--tour` without a file | 60 frames written; "Unknown option --tour-check; see --help"; "--tour needs a file or -" |
| A fresh `ci` build with a warm cache, against one with `CCACHE_DISABLE=1` | Warm: 8 s, 135 of 137 hits (the two misses are the changed `main.cpp`); cold: 96 s |
| `clang-format` 23.1.5 `--dry-run --Werror` on the changed C++ files | Clean |
| `actionlint` on both workflows | Clean, as on `main` |
| `python3 external/Kinetra/tools/check_docs.py`; `python3 tools/check_docs.py` in Kinetra | All links resolve in 141 and 119 Markdown files |
| `check_copies.py --term tour-check --term require_demo_terrain --term 'start check' --term 'tour verified' --term 'the tour included'`, and `git grep --recurse-submodules` for the removed names | Left: the roadmap item that describes this change, the design documents, the review lesson's history and `main.cpp`'s comment that names the removed option |
| Kinetra#112's CI | Green on Linux and both Windows toolchains, on `@v4` and again on `@v5`. Every compile went through ccache: CLANG64 made 101 cacheable calls with 35 hits inside one run, since `windows-headless` and `windows-native` share objects; the restore found no cache, as expected before the first run on `main` |
| This pull request's CI | Recorded in the pull request |

## Pull request

Kinetra: **ci: keep ccache between runs, saved by a run on main**

Kinetra-Lab: **ci: the tour's tests out, ccache kept between runs**

The first step of the *Lean process and documentation reset* (roadmap). In Lab, no test plays the tour any more: `--tour-check` and the start check go, as decided on 2026-11-30, and the tour only has to compile. In both repositories, every compile of CI's Linux and Windows jobs goes through ccache, restored from the newest cache of `main`; CI now also runs on a push to `main`, and only that run saves the cache, because a pull request's cache is visible to that pull request only. Locally a fresh `ci` build of Lab takes 8 s with a warm cache instead of 96 s. Kinetra merges first; Lab needs nothing from it. Design, decisions, verification and review: this document.

## Open points

- After the merge: check that the run on `main` saved the caches, and that the next pull request restores them with a high hit rate.
