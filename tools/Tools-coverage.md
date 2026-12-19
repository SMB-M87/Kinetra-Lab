# Coverage report

`coverage_report.py` reports which lines, functions and branches of Lab's logic the test suites run. The `coverage` preset builds the headless code with GCC's coverage counters and runs the logic suites; the script hands the counters to [gcovr](https://gcovr.com) and writes a table per module. CI does this on every push to `main` and on a manual run (the `coverage` entry of the `linux` job): the table goes into the run's summary, and every file's lines into the `coverage-report` artifact, which the [Site workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml) publishes for `main` at [`/coverage/`](https://smb-m87.github.io/Kinetra-Lab/coverage/). It reports and sets no minimum, so a review sees what a change leaves untested.

## Table of contents

- [Use](#use)
- [What it counts](#what-it-counts)
- [Reading the report](#reading-the-report)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Agent rules](Work-agent-guide#verification-in-lab) · [CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) · [Kinetra's test kinds](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#test-kinds)

## Use

```sh
cmake --workflow --preset coverage                 # build-coverage/: Debug, --coverage, the suites without soak runs
python3 -m venv .venv-gcovr && .venv-gcovr/bin/pip install gcovr==8.9
python3 tools/coverage/coverage_report.py --gcovr .venv-gcovr/bin/gcovr   # into coverage-report/
```

| Option | Effect |
| --- | --- |
| `--gcovr PROGRAM` | The gcovr to run; CI pins 8.9 (`GCOVR_VERSION` in `ci.yml`) |
| `--build DIR` | The coverage preset's build directory, `build-coverage` by default |
| `--output DIR` | Where to write; `coverage-report` by default |
| `--title TEXT` | The HTML report's title; CI names the branch and commit (`Kinetra-Lab logic coverage, main at 1a2b3c4`) |
| `--summary-only JSON` | Only turn a gcovr JSON summary into `summary.md`; the tests use it |

It writes `index.html` with every file's lines and branches, `summary.json` (gcovr's), and `summary.md`, the table. The exit status is 0, or 2 without a build directory or when gcovr fails. The counters add up over runs: build again, or delete the `.gcda` files, before a second report.

## What it counts

The files under `labs/demo/`, `labs/dotio/`, `labs/i4sim/`, `labs/shared/` and `tools/bench/` that the headless build compiles, headers included, without the tests and their helpers: they are the measuring stick. The presentations, the launcher and the capture tool need a window, so the headless build has none of them, and Kinetra counts its own. The preset counts as GCC does by default, not atomically: the experiment harness and some suites run threads, whose racing updates can give gcov a negative count (GCC bug 68080), which the report warns about once per file and counts as zero. gcovr also stops at a line count of 2³² or more, which it takes for that bug; the suites reach such counts for real (Dotio's crate contacts visit every slot of the enemy pool, about 4.3 billion times in CI on 2026-12-05), so the report raises the threshold to 2⁴⁰ (`SUSPICIOUS_HITS`), far below the wrapped counts near 2⁶⁴ that the bug gives. `-fprofile-update=atomic` removed those races but made every suite about five times slower (5,350 against 1,156 test-seconds on 2026-12-04, four cores), and pushed CI's coverage job past its 45 minutes on a slow runner; without it the totals agreed within a line or a branch per file (96.3 % of lines either way, 88.3 % and 88.4 % of branches). The suites are those of the `coverage` test preset: every headless test but the soak runs (label `soak`), which repeat code that shorter tests reach. Branches that only an exception or the compiler adds are left out (`--exclude-throw-branches`, `--exclude-unreachable-branches`).

## Reading the report

A line of a module's table reads covered of total, per metric. A low figure in a module the change touches is a question for the review: which scenario of the change runs no test. For the lines themselves, open `main`'s report on the site, [smb-m87.github.io/Kinetra-Lab/coverage/](https://smb-m87.github.io/Kinetra-Lab/coverage/), or a run's artifact `coverage-report` and its `index.html`. The [Site workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml) publishes the report of CI's newest run on `main` there, when that run completes ([how](Tools-progress#how-it-is-published), SMB-M87/Kinetra-Lab#530); its title names the commit it measured, so a report one merge behind shows as such. CI keeps `main`'s artifact 90 days and a branch's 14. Coverage only says that a line ran, not that a test checked what it did.

## Changing this tool

| To | Change | Test with |
| --- | --- | --- |
| Count another module | `MODULES` in `coverage_report.py` | The module and totals cases in `tests/` |
| Change which tests run | The `coverage` test preset in `CMakePresets.json` | A local run of the workflow and the report |
| Change gcovr | `GCOVR_VERSION` in `ci.yml` | The pull request's own run, and its summary |
| Change how the site gets the report | The *Unpack main's coverage report* step of `site.yml`, and the upload's retention in `ci.yml` | The step's queries against the real runs; the first run on `main` |

## Tests

`kinetra_coverage_report` (`tests/test_coverage_report.py`, unit) covers the modules of the files, the totals per module and in all, the table, and a JSON summary turned into `summary.md`. It runs on Linux and needs no gcovr.

```sh
ctest --preset dev -R '^kinetra_coverage_report$'
```
