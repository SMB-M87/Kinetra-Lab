# Experiment history

The results of the [experiment harness](Tools-bench) per commit of `main`, charted on the Pages site at [`/bench/`](https://smb-m87.github.io/Kinetra-Lab/bench/) ([#531](https://github.com/SMB-M87/Kinetra-Lab/issues/531)). Without it, a change that makes a lab worse shows only when someone runs `compare_with_main.sh` by hand; here it shows as a step in a line. CI runs each lab's standard experiment after a push to `main`, the Site workflow appends the result to the data branch `bench-data`, and draws the page from it.

## Table of contents

- [How a point gets there](#how-a-point-gets-there)
- [What is measured](#what-is-measured)
- [The point](#the-point)
- [Reading the page](#reading-the-page)
- [Use](#use)
- [Decisions](#decisions)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Experiment harness](Tools-bench) · [Progress page](Tools-progress) · [CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) · [After CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) · [Site workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml)

## How a point gets there

```mermaid
flowchart LR
    Push["push to main"] --> Bench["ci.yml: job bench<br/>(read-only token)"]
    Bench -->|"standard.json of each lab,<br/>record_point.py"| Artifact["artifact bench-point"]
    Artifact --> Data["after-ci.yml: job bench-data<br/>(CI's workflow_run, contents: write)"]
    Data -->|"append_point.py checks it"| Branch["branch bench-data:<br/>results.jsonl"]
    Branch --> Site["after-ci.yml calls site.yml<br/>(publishes only when Pages is on)"]
    Site -->|"build_page.py"| Page["/bench/"]
```

*Takeaway:* the job that runs the built code has a read-only token; the job that may write runs nothing from it and appends only a point it checked field by field.

- **`bench`** in [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) runs on a push to `main` and on a manual run, never on a pull request, and like `linux` not for a docs-only push, which changes no result. It builds `kinetra_bench` with the `headless` preset (Release), runs every experiment of [charts.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/charts.json) with all of the runner's threads, and uploads `record_point.py`'s point as the artifact `bench-point`. It reports and never gates: it is no part of `checks`, and `continue-on-error` keeps a failed or slow measurement from turning `main` red.
- **`bench-data`** in [after-ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) runs when CI's run completes, only for a run of a push to `main` in this repository (the rule of the coverage report, [#530](https://github.com/SMB-M87/Kinetra-Lab/issues/530)), whether Pages is on or not, so the history starts at the merge. It downloads only the artifact `bench-point`, into a new empty folder, reads only its `point.json`, and runs `append_point.py` from `main`, which checks every field, refuses a point of another commit than the run's, and writes the line anew. It commits to `bench-data` and pushes; a push refused because another run appended first is retried with that point fetched, up to five times.
- **`site.yml`** builds `/bench/` from `bench-data`'s `results.jsonl` and links it from `/progress/` (*Experiment results*); without the branch, the site has neither. `after-ci.yml` calls it after `bench-data`, also when that failed, so a deploy shows the point just appended; it is the one path that publishes after a merge, since `site.yml` has no `push` trigger ([#1001](https://github.com/SMB-M87/Kinetra-Lab/issues/1001)). `site.yml` itself never writes: `release.yml` calls it with `contents: read`, and GitHub refuses a called workflow whose jobs ask for more than the caller grants, whatever their `if`.
- **No point** for a commit whose CI run the next push cancelled, a docs-only push, or a failed measurement: the page then names the range of commits between two points ([reading the page](#reading-the-page)).
- **The first point** makes the branch, with a README, and shares no history with `main`. If a ruleset limits creating or updating branches, the job fails with that hint: allow `bench-data` for GitHub Actions.

## What is measured

[charts.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/charts.json) lists the experiments and, per experiment, the `runs.csv` columns the page charts, each with a label and optionally `better` (`higher` or `lower`). The experiments are each lab's `standard.json`, the refactor's safety net with committed recordings: about 3.5 minutes on four cores (measured on 2026-12-11: i4sim 168 s, Demo 42 s, Dotio 9 s).

- **Seeded scores** are what the page judges. A seeded run gives the same results for the same code and compiler on any machine, so a line moves only at a commit that changed what a lab does, never by chance.
- **Timings** are not: a shared runner varies by 10 % and more from run to run. They are kept out of the means and the digest, and only each experiment's wall time is kept and drawn, on its own chart, as a trend to read over many commits.

## The point

One line of `results.jsonl` per measured commit, compact JSON with sorted keys:

| Field | Meaning |
| --- | --- |
| `format` | 1 |
| `commit`, `kinetra` | Lab's commit, as CI measured it, and its Kinetra commit (from `run.json`) |
| `date` | The commit's date in UTC; the page orders points by it |
| `run`, `compiler` | The CI run, and the compiler of the build (`GCC 13.3.0`) |
| `experiments[]` | Per experiment: `lab`, `file`, the `fingerprint` of its text, `wall_s`, `jobs`, and per variant its `digest` and per scenario `runs` and `means` |
| `means` | Per numeric column of `runs.csv` the mean over the scenario's seeds; not the seed, the replay command, `first_violation_tick`, the fingerprints or the timings (`elapsed_ms`, `ticks_per_second`) |
| `digest` | The first 16 hex digits of a SHA-256 of the variant's rows without the timings: any change of a result changes it, also one the means hide |

A point is about 36 kB, so a thousand merges make about 36 MB, which git packs much smaller. `append_point.py` refuses a point over 200 kB.

## Reading the page

- **Per experiment** a table, one row per variant and one column per charted metric (↑ higher is better, ↓ lower is better). Each cell is a sparkline over the last 100 measured commits, oldest left, with the newest value under it. A value is the mean over the scenarios of each scenario's mean, as `comparison.csv` pools a baseline mean. Each sparkline has its own scale, spanning at least 2 % of its values, so a variant far from the others hides no step of another, and a change of a fraction of a percent stays small. Hover a point for its commit and value.
- **A line breaks** where the experiment's text or the compiler changed: those results do not compare, so no line joins them.
- **Where the results changed** lists, newest first, each pair of neighbouring points whose digests differ: the variants, their charted means before and after with the change and *better* or *worse*, and the range of commits between the two points, with a compare link and the pull requests merged in it. A step lies somewhere in that range, not necessarily in its last commit, since a commit can have no point.

## Use

```sh
cmake --preset release && cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/history/i4sim
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/history/demo
python3 tools/bench/history/record_point.py --out /tmp/history/point.json /tmp/history/i4sim /tmp/history/demo
python3 tools/bench/history/append_point.py --point /tmp/history/point.json --commit "$(git rev-parse HEAD)" --data /tmp/history/data
python3 tools/bench/history/build_page.py --data /tmp/history/data/results.jsonl --out /tmp/history/site/bench
```

To read the real history: `git fetch origin bench-data && git show FETCH_HEAD:results.jsonl > /tmp/results.jsonl`, then `build_page.py --data /tmp/results.jsonl`. `record_point.py` takes the outputs of one build; `build_page.py` names the pull requests between two points from this checkout's first-parent history of `main`.

## Decisions

| Date | Decision | Why |
| --- | --- | --- |
| 2026-12-11 | The three standard experiments, seeded scores charted, wall time only as a noisy trend (decided by the orchestrator, #531's first open question) | Seeded scores move only where behavior changed; the standard set is already maintained, with recordings |
| 2026-12-11 | No comment on a pull request at a step (decided by the orchestrator, #531's second open question) | A behavior change on `main` is usually intended and judged in its pull request; means cannot give the paired verdict, so a comment would be noise |
| 2026-12-11 | Measure in CI with a read-only token; append in `after-ci.yml` with the write token, running nothing from the artifact, then call `site.yml` | The rule of #874 and #879: only a CI run of a push to `main` in this repository delivers; first planned in `site.yml`, which `release.yml` calls with `contents: read` (review of #881) |
| 2026-12-11 | A data branch, one JSON line per point, every result column kept | One file to append and read; later charts need no rerun |
| 2026-12-11 | A sparkline per variant and metric, on its own scale, no scripts, the look of `/progress/` | One shared scale let one variant far off the others flatten every step of the rest |

## Changing this tool

- **Another metric:** add it to [charts.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/charts.json); the history already holds every column, so its sparkline has the past too. `kinetra_bench_history_smoke` fails on a column the lab's `runs.csv` lacks.
- **Another experiment:** add it to [charts.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/charts.json), which CI's `bench` job reads, and check the job's time against its 15-minute step limit. Its history starts at the merge.
- **A changed experiment file** gets a new fingerprint and starts a new line; nothing else is needed.
- **A new field of the point:** raise `FORMAT` in `record_point.py` and `append_point.py` together, accept the old format in `build_page.py`, and keep old lines readable.

## Tests

| Test | Checks |
| --- | --- |
| [test_history.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/tests/test_history.py) (`kinetra_bench_history`) | `record_point.py` on both `runs.csv` layouts, the means, the digest that ignores timings; `append_point.py`'s refusals (another commit, format, keys, names, file paths, non-finite numbers, size, an experiment twice) and its idempotence; `build_page.py`'s empty history, sparklines, change ranges with their pull requests, line breaks at a new experiment text, order and escaping |
| [smoke_history.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/tests/smoke_history.py) (`kinetra_bench_history_smoke`) | The three scripts on real outputs of each lab's `smoke.json`, and every charted column in its lab's `runs.csv` |
