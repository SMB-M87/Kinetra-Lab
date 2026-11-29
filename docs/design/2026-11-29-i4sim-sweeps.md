# i4sim sweeps: many runs side by side

Status: accepted · Branch: `ccr-d77d12ca-kyd0cu` · Related: [roadmap: thorough i4sim tests](../roadmap.md#next), [motion benchmark](../../labs/i4sim/tests/README.md#motion-benchmark), [performance](../performance.md)

The first step of the roadmap item *Thorough i4sim tests: parallel sweeps, a physical time step and convergence*, which the user reshaped on 2026-11-29 from *i4sim toward a million ticks per second*. A sweep file names floors, seeds, a tick budget and named modes; `kinetra_i4sim_sweep` runs every combination on all cores, each run its own `Simulation`, and writes one table per run and one per mode. It can compare itself with an earlier sweep, so that "every result unchanged" is one command, and it prints the command that repeats any one run.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Verification](#verification)
- [Review](#review)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

`kinetra_i4sim_motion_benchmark` runs floors × seeds for one motion configuration, one run after another on one core, and prints one CSV line per run ([motion_benchmark.cpp](../../labs/i4sim/tests/motion_benchmark.cpp)). Testing a change across configurations means one invocation per configuration and a script around them. Hotspot 18's check ran sixteen invocations from a shell script, four at a time, and compared the CSVs and 96 event logs with `cut`, `diff` and `cmp` ([design](../../external/Kinetra/docs/design/2026-11-29-stall-progress.md#verification)). Nothing in the repository repeats that, and a new reader cannot. The cloud machine has four cores, a desktop eight to sixteen; the benchmark uses one.

## Goals and non-goals

Goals:

- A sweep file (JSON) that names the floors, seeds, ticks and named modes of a sweep; a mode sets any field of `MotionSettings`, speed, force and horizon included.
- `kinetra_i4sim_sweep` runs every mode × floor × seed on a chosen number of threads, each run its own `Simulation`; its results do not depend on the number of threads.
- Per run: the benchmark's counters and a command that repeats only that run. Per mode: runs, products (mean, minimum, maximum), contacts, contact episodes, safety stops, stuck movers at the end, and the runs with a contact.
- `--compare DIR`: an earlier sweep's results against this one's, every column but the times, and event logs when both wrote them; it names every run that differs or is missing and exits with 1 then.
- A standard sweep in the repository, whose time on the cloud machine is recorded as its budget: the measure that replaces a million ticks per second.

Non-goals: parallelism inside one run; the physical time step and the convergence tests, the item's next steps; Demo and Dotio, which keep their own benchmarks; a window replay of a run.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Runner | A new C++ program, `kinetra_i4sim_sweep`, with a pool of threads | Chosen by the user on 2026-11-29 over a Python script that starts the benchmark per run and over `--jobs` in the benchmark. One process, no second language, and the runs read their settings directly. Threads are safe here: neither i4sim's simulation nor Kinetra's simulation module has a global or `static` variable that changes, so two `Simulation` objects share nothing |
| How a sweep is described | A JSON sweep file | Chosen by the user: repeatable, kept in Git, and the standard sweep lives in the repository. i4sim already reads JSON with nlohmann |
| What it writes | `runs.csv`, `summary.csv`, the summary on standard output, event logs on request | The user asked for the summary per mode, the comparison and the replay command, besides the table per run |
| Order of the output | The order of the matrix: mode, then floor, then seed, whatever thread finished first | A table that does not depend on the threads can be compared byte for byte but for its time columns |
| The run itself | Taken out of the benchmark into `i4sim::test::run_motion()`, which both programs call | One definition of what a run counts, so a sweep and the benchmark agree; the benchmark's output stays as it was |
| The replay command | `kinetra_i4sim_sweep FILE --run MODE/FLOOR/SEED` | Every mode field can be repeated exactly, speed and horizon included, which the benchmark's flags cannot; with `--events DIR` it writes that run's event log |
| Unknown fields in a sweep file | An error, with the field's name | A misspelled mode field would otherwise run the default and look like a result |
| The measure | The standard sweep's wall time against a `budget_seconds` in its file, reported, not enforced | Chosen by the user: a sweep within a set time. The time depends on the machine, so a run over budget is a signal, not a failure |

## Design

1. **`i4sim::test::run_motion(blueprint, seed, settings, ticks, keep_events)`** in `tests/include/i4sim/testing/motion_run.h`: configures the simulation, records events, ticks until the budget or the end, and returns a `MotionRun` with the counters the benchmark prints, the ticks run, the time, and the events when asked. The benchmark prints its CSV from it.
2. **The sweep file.**

   ```json
   {
     "ticks": 50000,
     "budget_seconds": 600,
     "blueprints": ["test-environment", "3840x2400", "8640x4800"],
     "seeds": [1, 2, 3],
     "modes": {
       "improved": {},
       "reciprocal-traffic": {"profile": "reciprocal", "parking_traffic": true, "junction_traffic": true}
     }
   }
   ```

   A floor is a catalog name, `test-environment` (the test fixture) or a path relative to the sweep file. A mode's fields are those of `MotionSettings`: `profile` (`improved`, `original`, `rvo`, `reciprocal`), `planner` (`heat`, `astar`, `off`), the policies as booleans, and `speed`, `force` and `horizon` as numbers, which `Simulation::configure_motion()` checks. Mode names are letters, digits, `-` and `_`.
3. **`kinetra_i4sim_sweep FILE [--jobs N] [--output DIR] [--events] [--compare DIR] [--run MODE/FLOOR/SEED]`.** It reads and checks the file and every floor before the first run. Threads take the next run of the matrix from a shared counter and store the result in its slot; the main thread writes the tables when all are done. `--jobs` defaults to the hardware's thread count. Without `--output` it prints the summary only.
4. **Comparison.** `--compare DIR` reads `DIR/runs.csv` and matches runs by mode, floor and seed; columns other than `elapsed_ms`, `ticks_per_second` and `replay` must be equal, and with `--events` both runs' logs byte for byte.
5. **The standard sweep**, `labs/i4sim/sweeps/standard.json`: five floors, ten seeds, the four profiles, the traffic policies, MAKE WAY with RIGHT OF WAY, predictive passing and Improved without SAFETY STOP, for 50,000 ticks; `budget_seconds` from its measured time on the cloud machine.

## Affected areas

`labs/i4sim/tests/motion_run.cpp`, `labs/i4sim/tests/include/i4sim/testing/motion_run.h`, `labs/i4sim/tests/motion_benchmark.cpp`, `labs/i4sim/tests/sweep.cpp`, `labs/i4sim/tests/sweep_main.cpp`, `labs/i4sim/tests/include/i4sim/testing/sweep.h`, `labs/i4sim/tests/sweep_tests.cpp`, `labs/i4sim/sweeps/`, `labs/i4sim/CMakeLists.txt`, `labs/i4sim/tests/README.md`, `labs/i4sim/README.md`, `tools/verify/impact.md`, `docs/performance.md`, `docs/roadmap.md`, this document and the design index. No simulation code and no blueprint field change.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| The benchmark prints what it printed before | Its default run (`--ticks 50000`) and a run with every policy flag, against `main`'s: every column but the times equal | Targeted |
| A sweep file is read as written, and an invalid one names its fault | New in `kinetra_i4sim_sweep_tests`: every mode field, floors by catalog name, fixture and path; an unknown field, a wrong type, an unknown profile or planner, a bad mode name, no seeds, a duplicate seed or mode, zero ticks, a floor that does not exist | Targeted |
| The matrix runs in its order and its results do not depend on the threads | New: a small sweep on one and on four threads gives the same rows but for the times, in mode, floor, seed order | Targeted |
| A run of a sweep equals the benchmark's run of the same configuration | New: one mode run through `run_motion()` and by the sweep, the same counters | Targeted |
| The summary sums and bounds the runs | New: a summary from hand-made runs | Targeted |
| A comparison finds every difference and every missing run, and ignores the times | New: equal tables, a changed counter, a missing run, an extra run, a changed time | Targeted |
| The program works end to end | New CTest: a tiny sweep with `--output`, then `--compare` with itself, exit 0; `--run` of one of its runs | Targeted |
| The standard sweep runs within its budget | Run once on the cloud machine; the time recorded in its file and in *Verification* | Targeted |

## Verification

To be filled.

## Review

To be filled.

## Pull request

To be filled.

## Open points

To be filled.
