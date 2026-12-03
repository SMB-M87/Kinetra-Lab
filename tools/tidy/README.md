# clang-tidy on changed files

`tidy_changed.py` runs clang-tidy with [.clang-tidy](../../.clang-tidy)'s checks on Lab's own C++ files that a change touches, and fails on any finding. CI runs it on every pull request (the `clang-tidy` entry of the `linux` job), so a finding never reaches review. Lab's code has none under these checks, so a file a change touches is clean before the change, and every finding is the change's own.

## Table of contents

- [Use](#use)
- [What it checks](#what-it-checks)
- [The checks](#the-checks)
- [When it fails](#when-it-fails)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Agent rules](../../.agents/README.md#verification-in-lab) · [CI](../../.github/workflows/ci.yml) · [Kinetra's editor and tools](../../external/Kinetra/docs/development.md#editor-and-tools)

## Use

```sh
cmake --preset tidy                                       # build-tidy/: compile commands, Clang
python3 tools/tidy/tidy_changed.py --base origin/main     # the files changed since the merge base
python3 tools/tidy/tidy_changed.py --base origin/main --list   # only name them
python3 tools/tidy/tidy_changed.py --all                  # every first-party file, after a change to .clang-tidy
```

| Option | Effect |
| --- | --- |
| `--base REF` | Check the files that differ between the merge base of `REF` and `HEAD` and the working tree, untracked files included |
| `--all` | Check every tracked first-party file |
| `--build DIR` | The build directory with `compile_commands.json`; `build-tidy`, which the `tidy` preset configures, by default |
| `--jobs N` | Files checked at once; the number of processors by default |
| `--clang-tidy PROGRAM` | The clang-tidy to run; the tests give a stand-in |
| `--list` | Print the files and exit |

The exit status is 0 when every file is clean, 1 when one has a finding, and 2 on a usage or Git error, or without compile commands. It needs Python 3, Git and clang-tidy 18 or later (Ubuntu 24.04's `clang-tidy`). A file takes about half a minute, most of it parsing the headers it includes; all of Lab's take about six minutes on four processors.

## What it checks

The `.h` and `.cpp` files under `labs/`, `launcher/` and `tools/`; Kinetra in `external/` has its own checks. A source file is checked with its compile command from the `tidy` preset: Clang, Debug, the applications and every test, graphics included, so every file of the tree has one; the preset only configures, and the tool first generates the headers the build writes (`launcher/preview_pixels.h`, `tools/bench/generated/bench_build_info.h`), which it reads from `build.ninja`. A changed header is checked through a source file that includes it, one of its own module when there is one, so it is parsed with that file's include paths and definitions; a header no source includes is checked on its own. The findings in the Lab headers a source file includes count too (`HeaderFilterRegex`); Kinetra's and the system's do not.

## The checks

`.clang-tidy` holds a curated set: `bugprone-*`, `performance-*` and a few `modernize-*` and `readability-*` checks, and the naming of the [conventions](../../external/Kinetra/docs/conventions.md#naming). Its comments give the reason for every check that is left out: either it disagrees with a convention, such as `performance-enum-size`, which asks for 8-bit enums where the conventions use the default, or it reported only false positives on this code.

## When it fails

Each file with a finding is printed with clang-tidy's message, the check's name in brackets. Fix the cause. A finding the check gets wrong in one place takes a `// NOLINT(<check>): <reason>` on that line; a check that is wrong for the codebase is removed from `.clang-tidy` with its reason, in its own commit, and the next `--all` run shows what that changes.

## Changing this tool

| To | Change | Test with |
| --- | --- | --- |
| Add or remove a check | `.clang-tidy`, with the reason for a removal | `tidy_changed.py --all`, which must stay clean |
| Check another directory | `FIRST_PARTY` in `tidy_changed.py`, and `HeaderFilterRegex` | The selection case in `tests/` |
| Change what CI runs | The `clang-tidy` entry of `linux` in `ci.yml` | The pull request's own run |

## Tests

`kinetra_tidy_changed` (`tests/test_tidy_changed.py`, unit) covers the selection of files, the merge base, uncommitted and untracked files, the generated headers of a `build.ninja`, the source a header runs through, and the exit status with a stand-in clang-tidy in a temporary repository. It runs on Linux.

```sh
ctest --preset dev -R '^kinetra_tidy_changed$'
```
