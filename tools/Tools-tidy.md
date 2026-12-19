# clang-tidy on changed files

`tidy_changed.py` runs clang-tidy with [.clang-tidy](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.clang-tidy)'s checks on Lab's own C++ files that a change touches, and fails on any finding. CI runs it on every pull request (the `clang-tidy` entry of the `linux` job), so a finding never reaches review, and shows its findings in the **Security and quality** tab next to CodeQL's ([code scanning](#code-scanning)). Lab's code has none under these checks, so a file a change touches is clean before the change, and every finding is the change's own.

## Table of contents

- [Use](#use)
- [What it checks](#what-it-checks)
- [The checks](#the-checks)
- [When it fails](#when-it-fails)
- [Code scanning](#code-scanning)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Agent rules](Work-agent-guide#verification-in-lab) · [CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) · [Kinetra's editor and tools](https://github.com/SMB-M87/Kinetra/wiki/Work-development#editor-and-tools)

## Use

```sh
cmake --preset tidy                                       # build-tidy/: compile commands, Clang
python3 tools/tidy/tidy_changed.py --base origin/main     # the files changed since the merge base
python3 tools/tidy/tidy_changed.py --base origin/main --list   # only name them
python3 tools/tidy/tidy_changed.py --all                  # every first-party file, after a change to .clang-tidy
python3 tools/tidy/tidy_changed.py --base origin/main --sarif tidy.sarif   # also as SARIF
```

| Option | Effect |
| --- | --- |
| `--base REF` | Check the files that differ between the merge base of `REF` and `HEAD` and the working tree, untracked files included |
| `--all` | Check every tracked first-party file |
| `--build DIR` | The build directory with `compile_commands.json`; `build-tidy`, which the `tidy` preset configures, by default |
| `--jobs N` | Files checked at once; the number of processors by default |
| `--clang-tidy PROGRAM` | The clang-tidy to run; the tests give a stand-in |
| `--list` | Print the files and exit |
| `--sarif FILE` | Also write the findings to `FILE` as SARIF 2.1.0, an empty log when there are none or no file changed |

The exit status is 0 when every file is clean, 1 when one has a finding, and 2 on a usage or Git error, or without compile commands. It needs Python 3, Git and clang-tidy 18 or later (Ubuntu 24.04's `clang-tidy`). A file takes about half a minute, most of it parsing the headers it includes; all of Lab's take about six minutes on four processors.

## What it checks

The `.h` and `.cpp` files under `labs/`, `launcher/` and `tools/`; Kinetra in `external/` has its own checks. A source file is checked with its compile command from the `tidy` preset: Clang, Debug, the applications and every test, graphics included, so every file of the tree has one; the preset only configures, and the tool first generates the headers the build writes (`launcher/preview_pixels.h`, `tools/bench/generated/bench_build_info.h`), which it reads from `build.ninja`. A changed header is checked through a source file that includes it, one of its own module when there is one, so it is parsed with that file's include paths and definitions; a header no source includes is checked on its own. The findings in the Lab headers a source file includes count too (`HeaderFilterRegex`); Kinetra's and the system's do not.

## The checks

`.clang-tidy` holds a curated set: `bugprone-*`, `performance-*` and a few `modernize-*` and `readability-*` checks, and the naming of the [conventions](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#naming). Its comments give the reason for every check that is left out: either it disagrees with a convention, such as `performance-enum-size`, which asks for 8-bit enums where the conventions use the default, or it reported only false positives on this code.

## When it fails

Each file with a finding is printed with clang-tidy's message, the check's name in brackets. Fix the cause. A finding the check gets wrong in one place takes a `// NOLINT(<check>): <reason>` on that line; a check that is wrong for the codebase is removed from `.clang-tidy` with its reason, in its own commit, and the next `--all` run shows what that changes.

## Code scanning

With `--sarif`, the tool turns clang-tidy's diagnostic lines (`file:line:col: warning: message [check]`) into a SARIF log: one result per finding, its path from Lab's root, its first check as the rule with the check's documentation page, and the level clang-tidy gave it before `--warnings-as-errors` (a compile error stays an error). Notes and lines outside Lab are left out, and a header's finding seen from two sources counts once.

CI's `clang-tidy` entry uploads that log with `github/codeql-action/upload-sarif` under category `clang-tidy`, also when a finding failed the step, so the findings show in the **Security and quality** tab and on the pull request's diff, with a history, and can be dismissed with a reason. The failed step stays the gate; the tab only shows. A fork's pull request has no right to upload and skips it.

Each upload holds only the files that run checked, and replaces the previous upload of its branch, so a finding fixed in the next push closes. On `main` the gate keeps every file clean, so its uploads are empty and the tab shows open findings only on pull requests. A change to `.clang-tidy` is checked with `--all` before it merges ([The checks](#the-checks)).

## Changing this tool

| To | Change | Test with |
| --- | --- | --- |
| Add or remove a check | `.clang-tidy`, with the reason for a removal | `tidy_changed.py --all`, which must stay clean |
| Check another directory | `FIRST_PARTY` in `tidy_changed.py`, and `HeaderFilterRegex` | The selection case in `tests/` |
| Change what CI runs | The `clang-tidy` entry of `linux` in `ci.yml` | The pull request's own run |
| Change the SARIF | `findings` and `sarif` in `tidy_changed.py` | The SARIF cases in `tests/`, and the upload step of the pull request's own run |

## Tests

`kinetra_tidy_changed` (`tests/test_tidy_changed.py`, unit) covers the selection of files, the merge base, uncommitted and untracked files, the generated headers of a `build.ninja`, the source a header runs through, the SARIF of clang-tidy's lines, and the exit status and SARIF file with a stand-in clang-tidy in a temporary repository. It runs on Linux.

```sh
ctest --preset dev -R '^kinetra_tidy_changed$'
```
