# Verification by impact

`verify_impact.py` reads the changed paths of a branch and shows, or with `--run` runs, the verification that [Verification in Lab](../../.agents/README.md#verification-in-lab) asks for: the level, the build targets and CTest regex per preset, and the docs and copies checks. It takes the targets from one table, [impact.md](impact.md), which the agent rules link, so an agent, the `verify` skill and a developer choose the same checks.

## Table of contents

- [Use](#use)
- [How it decides](#how-it-decides)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)
- [Open points](#open-points)

[Table](impact.md) · [Agent rules](../../.agents/README.md#verification-in-lab) · [Design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-verify-impact-script)

## Use

```sh
python3 tools/verify/verify_impact.py                 # the plan for this branch against origin/main
python3 tools/verify/verify_impact.py --run           # run it; exit 1 when a check failed
python3 tools/verify/verify_impact.py --run --graphics   # also the optional graphics tests
python3 tools/verify/verify_impact.py --run --fuzz      # also the fuzz rows (needs Clang with libFuzzer)
python3 tools/verify/verify_impact.py --files labs/dotio/src/simulation.cpp   # classify given paths
```

| Option | Effect |
| --- | --- |
| `--base REF` | Compare with the merge base of `REF` (default `origin/main`, else `main`); for a stacked step, the branch below |
| `--files PATH ...` | Classify these paths instead of the branch's changes |
| `--run` | Run the checks: `check_docs.py`, `check_copies.py`, then per preset a configure when its build directory is missing, the build and the tests |
| `--graphics` | With `--run`, also run the tests of `graphics` rows, which are optional quick feedback |
| `--fuzz` | With `--run`, also configure, build and test the `fuzz` rows in the `fuzz` preset, which needs Clang with libFuzzer |
| `--preset NAME` | Preset for the `dev` rows, for example `release` for a quick run of the long i4sim and Demo suites |
| `--term TEXT` | An old wording for `check_copies.py`; repeat it for every wording the change rewords |

The plan lists each changed path with the rows it took, the level, the notes of those rows and the commands. It always ends with two reminders that no table can replace: search each moved key word with `git grep --recurse-submodules -n -i`, and at the Full level read the pull request's checks. Under `--run`, a failed configure or build stops the run, and a table reports each check as passed, failed or not run.

## How it decides

```mermaid
flowchart TD
    P[changed path] --> K{external/Kinetra?}
    K -- yes --> R{Kinetra range<br/>build-free?}
    R -- yes --> Docs
    R -- no --> KF[Full: Lab rows of external/Kinetra/...<br/>and Kinetra's table, if present]
    K -- no --> B{build-free by needs_build.sh,<br/>and no row names it exactly?}
    B -- yes --> Docs
    B -- no --> M{rows apply?}
    M -- none --> Full[Full, named as unmapped]
    M -- yes --> L[their highest level]
```

- **Changed paths** are `git diff --no-renames --name-only <merge base> HEAD`, plus `git diff HEAD` and untracked files, so a rename counts with both of its paths ([review lesson](https://github.com/SMB-M87/Kinetra-Lab/wiki/Review-lessons#ci)). A submodule with only uncommitted edits inside it does not count; a moved checkout does.
- **Build-free** comes from the four regex lines `docs`, `read_anyway`, `kinetra_unread` and `kinetra_read_anyway` of [needs_build.sh](../release/needs_build.sh), CI's decision, so the tool calls a change Docs exactly when CI skips its build.
- **The level** is the highest of all paths; rows of more than one area at the Targeted level or above make it Full. The reading rules are on the [table page](impact.md#reading-the-table).
- **A moved pointer** is diffed inside `external/Kinetra`, from the merge base's pointer to the checkout. A commit missing from the submodule's history makes it Full. Kinetra's targets come from `external/Kinetra/tools/verify/impact.md` when Kinetra has that table, and run in the Kinetra checkout with Kinetra's presets, because Lab's build does not register Kinetra's tests (`BUILD_TESTING` is off for the submodule in the root `CMakeLists.txt`).

## Changing this tool

| Change | Where |
| --- | --- |
| A new suite, executable or area | A row in [impact.md](impact.md), in the same commit as the CMake target |
| A new level rule | `classify` in `verify_impact.py`, the [reading rules](impact.md#reading-the-table) and [Verification in Lab](../../.agents/README.md#verification-in-lab) |
| A new build-free path | `needs_build.sh` only; the tool reads it |
| Renamed regex lines in `needs_build.sh` | `PATTERN_NAMES`; the tests fail until both agree |

## Tests

`tests/test_verify_impact.py` holds the unit tests: globs, the table parser and its errors, the build-free patterns read from the real `needs_build.sh`, the classification of each kind of path, the pointer cases, the commands, the changed paths of a temporary Git repository with a rename, and the table itself: every target must be declared in CMake, and every Lab executable and suite named by a row. With a configured build tree, every regex of a built suite must select a test, and every registered test but the `soak` runs must be selected by a row. CTest runs them as `kinetra_verify_impact` on Linux (`ctest --preset dev -R '^kinetra_verify_impact$'`); directly:

```sh
python3 -B -m unittest discover -s tools/verify/tests -v
```

## Open points

- Kinetra's table in this format at `external/Kinetra/tools/verify/impact.md`, which turns Kinetra's [targeted tests](../../external/Kinetra/docs/testing.md#choosing-targeted-tests) into globs, and the `verify` skill in `external/Kinetra/.agents` calling this tool. Until then the tool shows a pointer move with engine changes as Full and points to Kinetra's testing page.
- `#ifdef _WIN32` code and a change to the Windows presets cannot be seen by path; the Windows row applies to them by hand.
