# Experiment harness

`kinetra_bench` runs an experiment: every variant × scenario × seed of one lab, headless, each run on its own on every hardware thread, and writes one line per run that a later run, on any machine, compares equal or not. It compares a candidate with a baseline on the same seeds, within one build or across two, with confidence intervals and a verdict by the lab's objective. It is the harness of the optimization track ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)); today it runs i4sim, Dotio and Demo, through the adapters in their test helpers, and replaces i4sim's sweep, whose files became [i4sim's experiments](../../labs/i4sim/tests/README.md#experiments), and the statistics of Dotio's behavior benchmark, now [Dotio's experiments](../../labs/dotio/README.md#experiments); [Demo's experiments](../../labs/demo/README.md#experiments) are its first benchmark.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Use](#use)
- [The comparison](#the-comparison)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[i4sim's experiments](../../labs/i4sim/tests/README.md#experiments) · [Dotio's experiments](../../labs/dotio/README.md#experiments) · [Demo's experiments](../../labs/demo/README.md#experiments) · [Kinetra's runner](../../external/Kinetra/src/experiment/README.md) · [Design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#the-statistical-harness)

## Purpose and scope

A refactor must keep every result, and an optimization must be judged on many seeds: both need the same runs, fast and repeatable. The runner and the statistics know no lab and live in Kinetra (`Kinetra::Experiment`); this tool reads the experiment file, asks the lab's adapter for each run, writes and compares the tables, and judges a candidate against a baseline by the lab's objective. Dotio's and Demo's objectives in the comparison and the invariants per tick are later steps of the [plan](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#plan-in-pull-requests).

## Use

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor --events \
    --recorded labs/i4sim/experiments/standard.recording.csv
```

| Option | Effect |
| --- | --- |
| `--jobs N` | Threads, at least 1; by default the hardware's |
| `--output DIR` | Writes `runs.csv`, `run.json` and the lab's summaries (i4sim: `summary.csv`, `floors.csv`; Dotio and Demo: `statistics.csv`); with a `baseline`, `comparison.csv` and `report.md` |
| `--events` | With `--output`: each run's event log under `events/VARIANT/`, and `recording.csv` |
| `--compare DIR` | Every column of `runs.csv` but the times equal to an earlier output's, and with `--events` the logs byte for byte |
| `--recorded FILE` | With `--events`: `recording.csv` equal to a committed recording, such as `standard.recording.csv` |
| `--variant`, `--scenario`, `--seed` | Repeatable filters; a comparison then leaves out the runs not run |

The summary per variant, the wall time against `budgetSeconds` and, with a `baseline`, the report go to the standard output. Exit codes: 0 done, every candidate better or equivalent; 1 a difference found by `--compare` or `--recorded`, or a candidate worse; 3 a candidate inconclusive; 2 invalid input or a run that failed.

## The comparison

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/original-reciprocal.json --output /tmp/known
./build-release/kinetra_bench compare /tmp/bench-main /tmp/bench-branch --output /tmp/compared
tools/bench/compare_with_main.sh labs/i4sim/experiments/standard.json      # origin/main against this checkout
tools/bench/compare_with_main.sh labs/i4sim/experiments/smoke.json --base HEAD -- --jobs 1
```

- **Within one build.** An experiment with `baseline` compares every other variant with that one; `run` writes `comparison.csv` and `report.md` with the runs. Without `baseline` it compares nothing, as the standard experiment, the refactor's safety net, does.
- **Across two builds.** `compare BASELINE_DIR CANDIDATE_DIR [--output DIR]` pairs two outputs of `run`, each variant with the same variant of the other output, by scenario and seed. Both must hold the same runs of the same experiment, by the fingerprint of its text in `run.json`; the experiment's own `baseline` plays no part. `compare_with_main.sh EXPERIMENT [--base REF] [--output DIR] [-- RUN OPTIONS]` does it all: it checks out the base (`origin/main`, fetched) as a worktree in `build-compare/base`, builds `kinetra_bench` there and in this checkout with the `release` preset, runs this checkout's experiment file with both, and compares; the outputs go to `build-compare/<experiment>/`. `--base HEAD` compares a commit with itself.

`report.md` is written for a pull request's *Verification* (D15): the verdict per candidate and the tier that decided, each tier pooled over the scenarios, the tiers per scenario, the counts that should be zero with the rule-of-three bound, the candidate's worst seed per scenario in the deciding metric with its replay command, and the descriptive metrics. `comparison.csv` has one line per candidate, metric and scenario, and one pooled over the scenarios (scenario `*`):

| Columns | Meaning |
| --- | --- |
| `candidate`, `baseline`, `metric`, `scenario`, `tier` | What is compared; `tier` only on the pooled line of a tier |
| `pairs`, `baseline_mean`, `candidate_mean` | Pooled, the mean over scenarios of each scenario's mean |
| `statistic`, `estimate`, `low`, `high`, `confidence` | The mean difference (`difference`) or mean log ratio (`log_ratio`) and its bootstrap interval; empty below ten pairs per scenario |
| `relative_change`, `relative_low`, `relative_high` | The same as a fraction of the baseline |
| `effect_size`, `wins`, `ties`, `losses`, `correlation`, `p_value` | `d_z`; pairs in which the candidate is better, equal or worse by the metric's direction; the correlation within pairs, which says what the pairing removed; the bootstrap p-value of no difference |
| `margin`, `verdict` | On a tier's pooled line: its margin in the units of its interval, and its verdict |
| `worst_seed`, `worst_value`, `worst_replay` | Per scenario: the candidate's seed with the worst value, and the command that repeats it |

## Concepts

| Term | Meaning |
| --- | --- |
| Experiment | A JSON file: `lab`, `seconds` (simulated per run, at each variant's own step), `scenarios`, `seeds` (a list, or a range `{"from": 1, "count": 30}`), `variants` (named JSON objects that the lab reads), and optionally `description` and `budgetSeconds`. Unknown properties are errors |
| Scenario | What a run is played on: for i4sim a floor (a catalog name, `test-environment` or a path relative to the file), for Dotio a difficulty, for Demo a showcase or Terrain with an agent count |
| Variant | What is compared: for i4sim a `motion` object in the [scenario format](../../labs/i4sim/blueprints/README.md#scenario-section-format), for Dotio an enemy tuning, for Demo the agents' avoidance model, passing and wander mode |
| Run | One variant, scenario and seed; every variant runs every scenario with every seed, which pairs the variants |
| Adapter | A lab's side: its scenarios, variants, one run, its columns, its event log and its summary |
| Recording | `recording.csv`: the compared columns of each run, the number of events in its log and an FNV-1a fingerprint of the log's bytes without carriage returns; small enough to commit |
| Baseline, candidate | The variant (or the output) compared with, and the one judged against it; a pair is one scenario and seed run by both, its difference candidate minus baseline |
| Metric | A number per run that the lab reads from `runs.csv`, with a direction (lower or higher is better), a pooling over scenarios (log ratio for a positive rate, difference for a count that can be zero) and, for counts that should be zero, the rule of three |
| Objective, tier | The lab's ordered list of tiers, each a metric and a margin, a fraction of the baseline; the other metrics are descriptive |
| Verdict | Per tier, from its interval pooled over the scenarios: *better* when it lies wholly on the better side of zero, *worse* when it reaches past the margin on the worse side, *equivalent* when it lies within the margin, *inconclusive* otherwise. A candidate's verdict is its first tier that is not equivalent, or *equivalent* |

## Structure

| File | Contents |
| --- | --- |
| [experiment_file.h](include/bench/experiment_file.h) | Reading an experiment file into Kinetra's matrix and the variants' JSON text |
| [tables.h](include/bench/tables.h) | `runs.csv` and `recording.csv`: headers, comparison, fingerprints, event logs |
| [comparison.h](include/bench/comparison.h) | The pairing of runs, the statistics per metric and scenario, the verdict, `comparison.csv` and `report.md` |
| [run_record.h](include/bench/run_record.h) | `run.json`: the experiment's file, fingerprint and text, the commits, the build, the threads and the times |
| [main.cpp](src/main.cpp) | The command line, the dispatch on `lab`, `run` over any adapter, and `compare` |
| [build_info.cmake](build_info.cmake) | Writes the commits of Lab and Kinetra into a generated header at every build, for `run.json` |
| [compare_with_main.sh](compare_with_main.sh) | The comparison with `origin/main`, or another base |
| [bench_adapter.h](../../labs/i4sim/tests/include/i4sim/testing/bench_adapter.h) | i4sim's adapter and its metrics and objective (`BenchMetrics`), target `kinetra_i4sim_bench_adapter` in i4sim's test helpers |
| [bench_adapter.h](../../labs/dotio/tests/include/dotio/testing/bench_adapter.h) | Dotio's adapter, target `kinetra_dotio_bench_adapter` in Dotio's test helpers |
| [bench_adapter.h](../../labs/demo/tests/include/demo/testing/bench_adapter.h) | Demo's adapter, target `kinetra_demo_bench_adapter` in Demo's test helpers |

## How it works

```mermaid
flowchart LR
    F[experiment.json] --> R[bench: read the file]
    R --> A[lab adapter: floors, variants]
    R --> M[kinetra::experiment_runs: matrix order]
    M --> P[kinetra::run_experiment: N threads]
    A --> P
    P --> T[runs.csv, run.json, summaries, events, recording.csv]
    T --> C[equal to an earlier output or a recording]
    T --> V[lab metrics: values per run]
    O[runs.csv and run.json of another build] --> V
    V --> S[pairs by scenario and seed: Kinetra's statistics]
    S --> J[verdict by the objective: comparison.csv, report.md]
```

*Takeaway:* the order of the runs and of the results is the matrix's (variant, scenario, seed), whatever thread finished first, so equal experiments give equal tables but for the times; and the comparison reads only `runs.csv`, so a run and a comparison of two outputs judge alike.

The file is read and the adapter built before any run, so a fault stops the tool at once. Each run writes its own event log from the thread that ran it and does not keep it; the main thread writes the tables after every run has ended. A run that throws stops the others at their next run, and its error is reported after every thread has stopped.

**The comparison.** The lab's metrics read each line of `runs.csv` (i4sim's at the variant's step, which the experiment's text gives), and the runs pair by scenario and seed. Per metric and scenario, Kinetra's `summarize_pairs` gives the means, `d_z`, the wins and the correlation, and a bootstrap of the differences (10,000 resamples, seed 5489, at least ten pairs) the interval and p-value. Pooled over the scenarios, `stratified_bootstrap` resamples within each scenario, every scenario weighing the same: by log ratio when every value is positive and the metric is a rate, by difference otherwise. Each tier's pooled intervals are taken at the confidence that Holm's step-down (`holm_levels`) gives each candidate among them, at a family-wise 5 %; with one candidate that is 95 %. The interval is turned so that positive is worse, relative for a log ratio and in the metric's units for a difference, with the margin as a share of the pooled baseline mean, and judged (`judge`, which takes *equivalent* from `kinetra::equivalent`). A run is deterministic, so the same outputs give the same report to the digit, but for a log ratio's last bit, which a C library may round otherwise.

## Invariants and contracts

- A run shares no state with another: its result does not depend on `--jobs`.
- `runs.csv` holds the lab's compared columns, the key first (variant, scenario, seed), then `elapsed_ms`, `ticks_per_second` and `replay`, the command that repeats the run alone. i4sim's keep the names of the sweep they replaced (`mode`, `blueprint`), so its recording compared equal across the move.
- A recording is the same on every machine and operating system, Dotio's only with the same C library ([why](../../labs/dotio/README.md#experiments)); a refactor keeps it, a deliberate behavior change records it anew in a commit of its own.
- `compare` judges only outputs of the same experiment text, by fingerprint, with the same runs; anything else is refused.
- Too few pairs give no interval, never a narrow one: such a tier is *inconclusive*. An A/A comparison (a variant against an equal copy, or one build against itself) gives every difference zero and every interval [0, 0], so every tier is *equivalent*.
- Ticks per second are reported, never decisive (D12): they depend on the machine and its load.

## Changing this module

| Change | Where | Check |
| --- | --- | --- |
| A new lab | An adapter in its test helpers with `Result` (with `ticks` and `seconds`), `columns`, `run`, `write_values`, `event_file` and `report`, its `lab` name in `run_command()` and its target in `kinetra_bench`'s link; for the comparison, a metrics type like i4sim's `BenchMetrics` (`metrics`, `objective`, `values()` of a `runs.csv` line) passed to `run_with()` and dispatched in `compare_command()`. A lab without one runs as before and compares nothing | The adapter's own tests; an experiment file run twice compares equal; an A/A comparison is equivalent |
| A metric or tier of a lab | Its metrics type; a tier's margin is the user's decision (D4) | The metrics' test at two steps; a change in the metric changes the verdict of the case that pins it |
| The verdict rule or the statistics | `judge()` and `compare()` here; the statistics in Kinetra | `kinetra_bench:*` pins each outcome on made-up runs whose answer is known |
| A field of the experiment file | `experiment_file.cpp`, its documentation here, and each lab's files | `kinetra_bench_tests`; every bundled experiment loads |
| A column of a lab | The lab's adapter, then its recording anew | The recording changes in that column only |

## Tests

`kinetra_bench_tests` (`kinetra_bench:*`) checks the experiment file and its faults, that every bundled i4sim experiment loads and that the standard recording lists its runs in the runner's order, and the comparison and recording of tables; [comparison_tests.cpp](tests/comparison_tests.cpp) checks the verdict rule at its bounds, A/A (zero differences, *equivalent*), a candidate worse or better on throughput alone, a higher tier deciding before a lower one and a change within the margin passing to the next, Holm's confidence for two candidates, too few pairs, a rate with a zero pooled by difference, the worst seed, the pairing and its faults, `comparison.csv`, `report.md`, the rule of three and `run.json`. `kinetra_bench_end_to_end` runs [smoke.json](../../labs/i4sim/experiments/smoke.json) twice with event logs and compares the two by output and by recording, repeats one run by its replay command, and checks that a changed recording, an unknown variant, `--jobs 0` and an unknown command are refused; then it compares the two outputs with `compare` (zero differences), runs [comparison-smoke.json](../../labs/i4sim/experiments/comparison-smoke.json) (Original's copy *equivalent*, Original at half the speed *worse* on throughput) and checks that `compare` refuses an output without `run.json` and two different experiments. `compare_with_main.sh` builds a second tree and is run by hand. The adapters' tests are `kinetra_i4sim_bench_adapter` ([i4sim's tests](../../labs/i4sim/tests/README.md#suites)), `kinetra_dotio_bench_adapter`, beside `kinetra_dotio_bench_smoke`, which runs Dotio's smoke experiment twice ([Dotio's tests](../../labs/dotio/README.md#tests)), and `kinetra_demo_bench_adapter`, beside `kinetra_demo_bench_smoke` ([Demo's tests](../../labs/demo/README.md#tests)); Demo's also compare a variant with itself and legacy steering with reciprocal avoidance through Kinetra's paired statistics.

```sh
cmake --build --preset dev --target kinetra_bench kinetra_bench_tests kinetra_i4sim_bench_adapter_tests \
    kinetra_dotio_bench_adapter_tests kinetra_demo_bench_adapter_tests
ctest --preset dev -R '^kinetra_(bench|i4sim_bench_adapter|(dotio|demo)_bench_adapter:|(dotio|demo)_bench_smoke$)'
```

## Open points

- Dotio and Demo have no metrics for the comparison: an experiment of theirs with a `baseline` runs, but compares nothing until their objective (D10, D11) has a metrics type.
- i4sim's objective uses today's columns: tier 1 counts SAFETY STOP's cuts above `negligible_cut_mm_s` and contacts, tier 3 waits by speed, and nothing leaves out a warm-up. i4sim's new metrics (every cut, waiting by displacement, `warmupSeconds`) replace them in the next step.
- The design's `summary.csv` per variant, scenario and metric is not written: i4sim's adapter writes its own `summary.csv` per variant. The comparison has the candidate's worst seed per scenario; the descriptive table per metric comes with i4sim's new metrics.
- With no margin on tier 1, two variants whose cuts differ only by chance are each *worse* than the other, so a change to steering is decided on tier 1 unless its cuts are equal; whether the rule should call that *inconclusive* is open with the user.
- `compare_with_main.sh` needs a base with `run.json`, so `origin/main` serves as a base once this comparison has merged.
