# Impact-based verification script

Status: implemented · Branch: `feat/verify-impact-script` · Related: [follow-up](../roadmap.md#later), [Verification in Lab](../../AGENTS.md#verification-in-lab), [Kinetra verification levels](../../external/Kinetra/docs/testing.md#verification-levels)

One command, `python3 tools/verify/verify_impact.py`, reads the changed paths and shows, or with `--run` runs, the level, build targets and CTest regex that Lab's verification table assigns them. The table moves from `AGENTS.md` into [tools/verify/impact.md](../../tools/verify/impact.md), with paths as globs, so the script and the agents read the same rows. Today every agent and developer maps paths to targets by hand, and a forgotten target is found only by CI or a reviewer.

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

- The table in [Verification in Lab](../../AGENTS.md#verification-in-lab) names its areas in prose ("`labs/i4sim/` logic (`simulation/`, `blueprint/`, `controller`)"), so each session translates the diff into targets and a regex by hand. The `verify` skill (`external/Kinetra/.agents/skills/verify/SKILL.md`, step 2) asks the same of every agent.
- The Docs decision is made twice: CI's `changes` job by the regexes in [needs_build.sh](../../tools/release/needs_build.sh), the author by reading the docs-only paragraph of `AGENTS.md`. When they differ, the author runs too little (a README change is read by `kinetra_capture_tests`) or too much.
- Kinetra's own table ([choosing targeted tests](../../external/Kinetra/docs/testing.md#choosing-targeted-tests)) is prose as well, and a pointer move that brings engine sources needs its targets. Lab's root `CMakeLists.txt` turns `BUILD_TESTING` off for the submodule, so Kinetra's suites build and run in the Kinetra checkout with Kinetra's own presets.

## Goals and non-goals

Goals:

1. One command lists the changed paths of the branch (committed against the merge base, plus uncommitted and untracked files) and prints the level, the targets and regex per preset, and the commands; with `--run` it runs them and reports each check as passed or failed.
2. The table lives in one file that the script parses and `AGENTS.md` links; an agent reads it as an ordinary Markdown table.
3. The Docs level follows CI exactly: the script reads the build-free patterns from `needs_build.sh`.
4. A path that no row names is Full, never Docs (fail closed), and the script names it.
5. A moved `external/Kinetra` pointer is Docs when its range is build-free, and otherwise Full with Kinetra's targets taken from Kinetra's table when Kinetra has one in the same format.
6. Unit tests guard the parser, the classification and the table itself (every target exists, every regex selects a test), and run as a CTest case in the existing CI runs.

Non-goals:

- No change to Kinetra, the `verify` skill in `external/Kinetra/.agents`, the pointer, `needs_build.sh` or any CI workflow. Kinetra's table and the skill join in a later step ([open points](#open-points)).
- The script runs no `ci`, `headless`, `graphics` workflow or `windows` preset: CI runs those ([Full](../../external/Kinetra/docs/testing.md#full)). It does not choose `--term` wordings for `check_copies.py`; the author passes them.

## Decisions

Settled with the user on 2026-11-28 (grilling, two rounds); every choice followed the recommendation except the Kinetra join.

| Decision | Choice | Why |
| --- | --- | --- |
| Where the table lives | Its own Markdown page, `tools/verify/impact.md`, columns Paths (globs) · Level · Preset · Targets · CTest regex · Note; `AGENTS.md` keeps the level rules and links it | Readable for agents, parseable for the script; as `.md` a table change stays docs-only in CI |
| Default behavior | Show the plan; `--run` configures when needed, builds and tests | A forgotten flag must not start a Debug build of minutes |
| How Kinetra's table joins (differs from the recommendation, a generic script that moves to Kinetra) | Lab's script also reads Kinetra's table on a pointer move | The user's choice: Lab stays the place where both tables meet. The question said Kinetra's suites build in Lab's tree; they do not (`BUILD_TESTING` is off for the submodule), so the script runs them in `external/Kinetra` with Kinetra's presets, which the choice did not depend on |
| How it reads Kinetra's table now | The same format at a fixed place, `external/Kinetra/tools/verify/impact.md`; while it is missing, the script reports Full and points to Kinetra's testing page | Parsing today's prose would break silently when Kinetra rewords it |
| Build-free paths | Read from the four regex lines of `needs_build.sh` | One source, so the local Docs level is exactly CI's skip; a test fails when the lines can no longer be read |
| Tests | Python `unittest` in `tools/verify/tests/`, registered as CTest `kinetra_verify_impact` on Linux | Runs in CI's existing `headless` and `ci` runs, with no extra run; the Windows builds skip it, since the tool is a Linux and WSL tool |
| Several areas | Rows of more than one area lift the level to Full | Kinetra's rule ([verify skill](../../external/Kinetra/.agents/skills/verify/SKILL.md), "files in more than one module") |

## Design

```mermaid
flowchart LR
    G[git diff base...HEAD<br/>+ status] --> C{build-free?<br/>needs_build.sh regexes}
    C -- yes --> D[Docs]
    C -- no --> R[rows of tools/verify/impact.md]
    R -- none --> F[Full, unmapped]
    R --> T[targets and regex per preset]
    P[external/Kinetra moved] --> K{Kinetra range<br/>build-free?}
    K -- yes --> D
    K -- no --> KT[Full + rows of<br/>Kinetra's impact.md, if present]
    D & F & T & KT --> O[plan, or --run]
```

**Table format.** One Markdown table in `tools/verify/impact.md`. *Paths* holds globs in backticks, matched against the repository-relative path: `*` stays within a directory, `**` spans directories, and a glob that starts with `!` excludes. A row matches a path when one of its plain globs matches and none of its exclusions do. Every matching row counts, so a file can lift the level and add targets in two rows. *Level* is Docs, Targeted or Full; *Preset* is `dev` or `graphics`; *Targets* is a space-separated list in backticks (may be empty); *CTest regex* is in backticks with `\|` for a pipe, as Markdown needs. Kinetra's later table uses the same columns, with paths relative to Kinetra's root; its rows run in `external/Kinetra`. Lab's rows may name `external/Kinetra/<path>` for a Kinetra file that a Lab test reads, as the capture row does for Kinetra's README and media.

**Classification.** For each changed path:

1. `external/Kinetra`: diff the merge base's pointer and the checkout inside the submodule. A range that matches only `kinetra_unread` and nothing of `kinetra_read_anyway` is Docs. Otherwise the pointer row of Lab's table applies (Full), each built Kinetra path takes the Lab rows of `external/Kinetra/<path>`, and Kinetra's table when it exists; without it the plan says to pick Kinetra's targets from its testing page. A commit that is not in the submodule's history makes it Full.
2. A path that matches `docs` and not `read_anyway` from `needs_build.sh` is Docs, unless a row names that exact path (the tool's own table, which its tests check).
3. Otherwise every matching row of Lab's table; with none, the path is Full and listed as unmapped.

The level is the highest of all paths; rows of more than one area, at the Targeted level or above, make it Full. Targets and regexes are grouped by preset.

**Output and `--run`.** The plan prints the changed paths with their rows, the level and per preset `cmake --build --preset <p> --target ...` and `ctest --preset <p> -R '(<r1>)|(<r2>)'`. Every level adds `check_docs.py` and `check_copies.py` (with the `--term` values given), and the reminder to `git grep --recurse-submodules` the moved key words. `--run` runs the checks in that order: `dev` builds and tests, the `graphics` builds; graphics tests only with `--graphics`, since they are optional quick feedback ([Verification in Lab](../../AGENTS.md#verification-in-lab)). A missing build directory is configured first. The exit status is 1 when a check failed. Full ends with "push and read the pull request's checks".

## Affected areas

- New: `tools/verify/verify_impact.py`, `tools/verify/impact.md`, `tools/verify/README.md`, `tools/verify/tests/test_verify_impact.py`, `tools/verify/CMakeLists.txt`.
- `CMakeLists.txt`: `add_subdirectory(tools/verify)` when testing is on.
- `AGENTS.md`: *Verification in Lab* links the table and the command instead of holding the table; the `tools/verify/` row is added. The anchor stays.
- `README.md` tree, `docs/README.md` (tool link), `docs/roadmap.md` (item to Now, later removed; follow-ups).

## Test plan

| Goal | Check |
| --- | --- |
| 1 changed paths | `test_changed_paths_*`: a temporary Git repository with a committed change, an uncommitted edit, an untracked file and a rename lists both sides of the rename and every file |
| 2 table parsing | `test_parse_*`: globs, exclusions, empty targets, `\|` in a regex; a malformed row is an error |
| 2 table content | `test_every_lab_target_has_a_row`: every Lab executable and suite is named by a row; `test_lab_table_targets_exist`: every target in `impact.md` is declared by a `kinetra_add_doctest` or `add_executable` in Lab; `test_lab_table_regexes_select_tests`: with the build directory CTest passes, each row whose suites are built has a regex that selects a test of `ctest -N` (graphics rows only in a tree with graphics tests) |
| 3 Docs like CI | `test_build_free_patterns_from_needs_build`: the four regexes are read from the real `needs_build.sh`; Markdown, `docs/`, `.agents/` are Docs, `README.md`, `docs/media/x.png`, `labs/i4sim/blueprints/README.md` are not |
| 4 fail closed | `test_unmapped_path_is_full` |
| 5 pointer | `test_pointer_*` with a fake range: build-free range Docs, `docs/media/` Full, source range Full with Kinetra's rows from a fixture table, missing table Full with the note, unknown commit Full |
| level rules | `test_several_areas_full`, `test_presentation_full_graphics`, `test_i4sim_logic_targeted` |

Level of this branch: Full (Python tool, CMake). Locally: the unit tests directly and through CTest in `dev`, the script's plan for this branch, `check_docs.py`, `check_copies.py`.

## Review

Author's review of the whole diff against `main` (75b3b59), with the [workflow checklist](../../external/Kinetra/docs/workflow.md#6-review):

- **Kinetra's suites are not in Lab's tree.** The grilling form said they were; `CMakeLists.txt:19-22` turns `BUILD_TESTING` off for the submodule. Kinetra's rows now run in `external/Kinetra` with its presets; the user was told, and the decision above records it.
- **Kinetra's README and media were missing from the capture row.** `test_kinetra_media_runs_lab_capture_tests` failed on the first run (no `kinetra_capture_tests` for a range with `docs/media/menu.gif`); the row now names `external/Kinetra/README.md` and `external/Kinetra/docs/media/**`, and the pointer step matches Lab rows against `external/Kinetra/<path>`.
- **The regex check passed without checking.** A mutated Dotio regex (`^kinetra_dotoi:`) passed, because Ninja's `help` target does not list the test executables, so every row with targets was skipped. The check now looks for the built executable in the build tree and a missing `_NOT_BUILT` placeholder, and the mutated regex fails it; in the `dev` tree all eight `dev` rows with a regex are checked.
- **`__pycache__` showed up as a changed path.** The tests set `sys.dont_write_bytecode`, CTest runs Python with `-B`, and a plan piped into `head` exits quietly.
- **Mutations** of the classification, each caught by a named test: an unmapped path as Docs (`test_unmapped_path_is_full`), no several-areas rule (`test_several_areas_are_full`), renames on (`test_changed_paths_...`), exclusions ignored (ten tests), the exact-name override dropped (`test_a_row_that_names_a_markdown_path_overrides_the_docs_shortcut`), a made-up target (`test_lab_table_targets_exist`).
- **Copies.** `check_copies.py` with `--term 'Changed area'`, `'table below'`, `'using the table'`: the rows removed from `AGENTS.md` are all in `impact.md`; `tools/capture/README.md:188` names the capture smoke command on purpose. Two copies stay, in Kinetra, which this step does not change: the `verify` skill's "Lab in Lab's `AGENTS.md`" (`external/Kinetra/.agents/skills/verify/SKILL.md:49`) and testing's "Lab keeps its own mapping in its AGENTS.md"; both still reach the table through *Verification in Lab*, and the follow-up item changes them.

## Verification

| Check | Result |
| --- | --- |
| `python3 -B -m unittest discover -s tools/verify/tests` | 31 tests passed, 1 skipped (the regex check, which needs a build tree) |
| The same with `KINETRA_VERIFY_BUILD_DIR=build-dev` after a full `cmake --build --preset dev` | passed, every `dev` row's regex checked |
| Mutations listed under [Review](#review) | each failed its test, and passed again once restored |
| `python3 tools/verify/verify_impact.py --run --term 'Changed area' --term 'table below' --term 'using the table'` on this branch | Full (rows of more than one area: build, capture, verify); `check_docs.py` passed, `check_copies.py` hits judged above, `kinetra_capture_tests` built, `ctest --preset dev -R '(^kinetra_capture:)\|(^kinetra_verify_impact$)'` 37/37 passed |
| `cmake --build --preset dev` (all targets) | passed, no warnings |
| `cmake --preset headless` and `ctest -N` | configures; `kinetra_verify_impact` is registered without the runtime |
| `--files` runs for i4sim presentation and logic, Dotio with the launcher registrations, `.clang-format` | the levels and commands of the table; `.clang-format` named as unmapped and Full |
| Coverage after Lab #175, #177, #178 and #180 merged | no new suite or executable; seven registered tests that no row selected, a gap the old `AGENTS.md` table had too (Demo's and Dotio's inspector traces, Dotio's behavior smoke and soak). The Demo, Dotio and shared rows now select them, except the soak run; `test_every_lab_target_has_a_row` and the coverage step of `test_lab_table_regexes_select_tests` keep it so, and each fails when the Dotio benchmark or its smoke run is dropped from the row |
| `ctest --preset dev -R '(_inspector_trace)\|(^kinetra_dotio_behavior_smoke$)'` | 7/7 passed |
| Coverage after Lab #176 merged | the coverage step failed on its four new `kinetra_launcher:seed-*` cases, which run `kinetra` in `dev`; a launcher `dev` row now selects them, and `ctest --preset dev -R '^kinetra_verify_impact$\|^kinetra_launcher:'` passes 5/5 |
| CI `linux` on `ef86e2c` | failed in `headless`: without the runtime no `kinetra` is built, so the launcher `dev` row's regex selected nothing. The regex check now skips a row unless every one of its targets is built; reproduced locally with `cmake --preset headless` (failed, then passed), and in `dev` a misspelled launcher regex still fails it |
| Pull request CI | passed on every head; see the pull request |

## Pull request

Title: `feat(tools): verification by impact from one table`

Summary: `python3 tools/verify/verify_impact.py` reads the changed paths of a branch and shows, or with `--run` runs, the level, targets and CTest regex that Lab's verification asks for. The table moves from `AGENTS.md` into `tools/verify/impact.md`, with paths as globs, so the script and the agents read the same rows.

Changes: the script, its table and README; unit tests registered as CTest `kinetra_verify_impact` (Linux); *Verification in Lab* links the table and keeps its rules in short; routing, functionality index, the repository tree and the documentation index name the tool; the roadmap item goes, and the follow-up *Kinetra's verification table for Lab's script* comes in *Later*.

Design: [Impact-based verification script](https://github.com/SMB-M87/Kinetra-Lab/blob/main/docs/design/2026-11-28-verify-impact-script.md). Docs exactly when CI skips the build (the regexes of `needs_build.sh`), Full for an unmapped path, rows of more than one area Full; a pointer move reads Kinetra's table in the same format when Kinetra has one.

Verification and review: the two sections above.

Dependencies and merge order: none. No Kinetra change, no pointer move, no CI workflow change; `needs_build.sh` is unchanged.

Follow-up: Kinetra's table in this format and the `verify` skill calling the script (roadmap, *Later*).

## Open points

- Kinetra's table in the same format at `external/Kinetra/tools/verify/impact.md`, and the `verify` skill in `external/Kinetra/.agents` calling the script, with the two Kinetra copies named under [Review](#review). A later step, with a Kinetra design document ([roadmap](../roadmap.md#later)).
