# i4sim sweeps: many runs side by side

Status: implemented · Branch: `ccr-d77d12ca-kyd0cu` · Related: [roadmap: thorough i4sim tests](../roadmap.md#next), [motion benchmark](../../labs/i4sim/tests/README.md#motion-benchmark), [performance](../performance.md)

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
| The replay command | `kinetra_i4sim_sweep FILE --mode M --floor F --seed S`: filters, each repeatable, which select the runs of a sweep | Every mode field can be repeated exactly, speed and horizon included, which the benchmark's flags cannot; with `--output DIR --events` it writes that run's event log. The design first had `--run MODE/FLOOR/SEED`; filters also run part of a sweep, and a floor given as a path, with `/` in it, cannot break them |
| A mode's format | A scenario's `motion` object, read by `parse_motion_settings()`, which `scenario.cpp` now exports and its loader uses | One way of writing motion settings in i4sim: a mode copies into a showcase scene and back, and the checks, names and errors are the scenario's. The first design listed the `MotionSettings` fields with a `planner` value of the benchmark's |
| The order of the modes | The file's order (`nlohmann::ordered_json`) | nlohmann sorts an object's keys by default, which would run and print the modes in the alphabet's order, not the reader's |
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

   A floor is a catalog name, `test-environment` (the test fixture) or a path ending in `.json`, relative to the sweep file. A mode is a showcase scenario's `motion` object ([format](../../labs/i4sim/blueprints/README.md#scenario-section-format)): `profile` (`improved`, `original`, `experimentalRvo`, `reciprocal`), `pathPlanning` and `heatmap`, the policies as booleans, and `speed`, `force` and `horizon` as numbers; `{}` is the defaults. Mode names are letters, digits, `-` and `_`, and run in the file's order.
3. **`kinetra_i4sim_sweep FILE [--jobs N] [--output DIR] [--events] [--compare DIR] [--mode M ...] [--floor F ...] [--seed S ...]`.** It reads and checks the file and every floor before the first run. Threads take the next run of the matrix from a shared counter and store the result in its slot; the main thread writes the tables when all are done. `--jobs` defaults to the hardware's thread count. Without `--output` it prints the summary only.
4. **Comparison.** `--compare DIR` reads `DIR/runs.csv` and matches runs by mode, floor and seed; columns other than `elapsed_ms`, `ticks_per_second` and `replay` must be equal, and with `--events` both runs' logs byte for byte. A run on only one side is a difference; for a filtered sweep only the runs it ran count. Exit codes: 0, 1 for differences, 2 for invalid input or a failed run.
6. **`parse_motion_settings(text, where)`** in `i4sim/blueprint/scenario.h`: the scenario's `motion` reader, exported for JSON text so the public header needs no JSON library.
5. **The standard sweep**, `labs/i4sim/sweeps/standard.json`: five floors (`test-environment`, `1680x960+`, `3840x2400`, `4320x2400`, `8640x4800`), seeds 1 to 10, and eight modes: the four profiles, Reciprocal with every traffic policy, Reciprocal with recovery, MAKE WAY and RIGHT OF WAY, Improved with predictive passing and Improved without SAFETY STOP, for 50,000 ticks: 400 runs; `budgetSeconds` 150, from its measured time on the cloud machine. `smoke.json` is two modes on one floor for 2,000 ticks, for the end-to-end test.

## Affected areas

`labs/i4sim/tests/motion_run.cpp`, `labs/i4sim/tests/include/i4sim/testing/motion_run.h`, `labs/i4sim/tests/motion_benchmark.cpp`, `labs/i4sim/tests/sweep.cpp`, `labs/i4sim/tests/sweep_main.cpp`, `labs/i4sim/tests/include/i4sim/testing/sweep.h`, `labs/i4sim/tests/sweep_tests.cpp`, `labs/i4sim/tests/sweep_end_to_end.cmake`, `labs/i4sim/sweeps/`, `labs/i4sim/include/i4sim/blueprint/scenario.h` and `labs/i4sim/src/blueprint/scenario.cpp` (`parse_motion_settings()`), `labs/i4sim/CMakeLists.txt`, `labs/i4sim/tests/README.md`, `labs/i4sim/README.md`, `tools/verify/impact.md`, `docs/performance.md`, `docs/roadmap.md`, this document and the design index. No simulation code and no blueprint field change; the scenario's reader is moved, not changed.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| The benchmark prints what it printed before | Its default run (`--ticks 50000`) and a run with every policy flag, against `main`'s: every column but the times equal | Targeted |
| A sweep file is read as written, and an invalid one names its fault | New in `kinetra_i4sim_sweep_tests`: every mode field, floors by catalog name, fixture and path, modes in the file's order; not JSON, an unknown property or setting, a wrong type, an unknown profile, a bad or duplicate mode name, no or a duplicate or out-of-range seed, ticks of 0, above the limit or not whole, a floor that does not exist or comes twice, a horizon or speed out of range | Targeted |
| The matrix runs in its order and its results do not depend on the threads | New: a small sweep on one and on four threads gives the same rows but for the times, in mode, floor, seed order | Targeted |
| A run of a sweep equals the benchmark's run of the same configuration | New, in the thread case: each run of the sweep against `run_motion()` called directly; and the benchmark, which calls `run_motion()`, against `main` in sixteen modes | Targeted |
| The summary sums and bounds the runs | New: a summary from hand-made runs | Targeted |
| A comparison finds every difference and every missing run, and ignores the times | New: equal tables, a changed counter, a missing run, an extra run, a changed time | Targeted |
| The program works end to end | New CTest `kinetra_i4sim_sweep_end_to_end`: `smoke.json` with `--output --events` on two threads, again on one compared with the first, exit 0; one run alone by its replay filters, compared with the first; an unknown mode, and `--output` and `--compare` on one directory, exit 2 | Targeted |
| The standard sweep runs within its budget | Run once on the cloud machine; the time recorded in its file and in *Verification* | Targeted |

## Verification

On 2026-11-29, against Lab `main` `d592580`, cloud machine with four cores, GCC 13.3:

- The motion benchmark after the refactor: `--ticks 50000 --events` in the sixteen modes of hotspot 18 (Release, `headless`), every column but the times equal to `main`'s and the 96 event logs byte-identical.
- `ctest --preset dev -R '(^kinetra_i4sim)|(^kinetra_verify_impact$)'`: 225 of 225, among them the seven `kinetra_i4sim_sweep` cases and `kinetra_i4sim_sweep_end_to_end`; the targets of the i4sim row built in `dev`, where warnings in `labs/i4sim` are errors: no warnings. `kinetra_i4sim_sweep` also builds in `headless`, without the runtime.
- The standard sweep in Release: 95 s on four threads, 373 s of runs (3.9 times one thread's work), within its budget of 150 s; again on three threads, 127 s, and `--compare` with the first: every one of the 400 runs equal but for the times.
- What the standard sweep shows, seeds 1 to 10, 50,000 ticks: no contact in any mode with SAFETY STOP; Improved without it touches in 45 of 50 runs (7,415 contacts, 962 episodes); RVO completes the fewest products (38.4 on average) and leaves the most movers stuck (124).
- After the review's fixes, `kinetra_i4sim_sweep` 7 cases and the end-to-end script pass again in `dev`, without warnings; with each fix undone, the case that covers it fails.
- The new cases fail as planned: a result stored in another run's slot (2 assertions), a comparison that skips `completed` (1), one that ignores a run the current sweep did not run (1), a filter that ignores the seeds (1), a summary that counts every run as touching (3).
- `clang-format`; `check_docs.py`; `check_copies.py`; `git grep --recurse-submodules` for `--run`, `motion benchmark` and the old roadmap wording.

## Review

The author's review of the diff against `main`, 2026-11-29:

- **Threads.** Every run builds its own `Simulation` from a copy of the floor's `Blueprint`; the sweep's floors, modes and seeds are only read while the threads run. Neither `labs/i4sim` nor Kinetra's simulation module has a global or `static` variable that changes (searched), and the C library's math functions they call are reentrant. Each thread writes only its runs' slots and their event files, which no two runs share, as two floors may not share a file name. The results are therefore those of one thread, which the thread case and the 400-run comparison show.
- **Errors.** A run that throws stops the other threads at their next run; the first failed run in the matrix's order is rethrown after all have joined, so no thread outlives the call. The file, every floor's blueprint and the filters are checked before the first run.
- **The benchmark.** Its loop moved into `run_motion()` unchanged: the settings it configures start from a default `MotionSettings`, which is what `Simulation::motion_settings()` held before, as no blueprint sets motion; the benchmark's output is the same in sixteen modes.
- **The scenario reader.** `parse_motion_settings()` is the old `motion()` with the error's location as a parameter; showcase scenes read as before (`kinetra_i4sim` and the controller suite load them).
- **An independent review** by a sub-agent found two bugs and two smaller points, all fixed in one commit, each with a check that fails without its fix but the second: `--output` and `--compare` on one directory compared the sweep with the results it had just written and reported it equal, now an error (exit 2, the end-to-end script), and the earlier `runs.csv` is read before the sweep runs; a thread that could not start left the started ones joinable, which ends the program, now they are stopped and joined and the error passes on (no test: a thread cannot be made to fail to start portably); `acceleration_change` was written with six digits, so movement that differed below them compared equal, now seventeen (the comparison case); and floors whose file names differ only in case would share an event log where the file system ignores case, now a duplicate (the invalid-file case).
- **Limits.** The time a sweep takes depends on the machine; the budget is reported, never enforced. `--compare` reads `runs.csv` only; it does not check that the earlier sweep ran the same file.

## Pull request

**feat(i4sim): sweeps, many headless runs side by side**, `ccr-d77d12ca-kyd0cu` → `main`.

### Summary

The first step of the reshaped roadmap item *Thorough i4sim tests*: `kinetra_i4sim_sweep` runs a sweep file's modes × floors × seeds on every hardware thread, each run its own `Simulation`, prints a summary per mode, writes `runs.csv` and `summary.csv`, compares a sweep with an earlier one run by run, and repeats any one run by its filters. The standard sweep, 400 runs, takes 95 s on the cloud machine's four threads against a budget of 150 s, which replaces the target of a million ticks per second.

### Changes

- `i4sim::test::run_motion()` (`motion_run.h`, `motion_run.cpp`): the motion benchmark's run, which the benchmark and the sweep share; the benchmark's output unchanged.
- `sweep.h`, `sweep.cpp`, `sweep_main.cpp`: the sweep file, its runs and filters, the pool of threads, the tables, the summary and the comparison; the `kinetra_i4sim_sweep` program.
- `parse_motion_settings()` in `scenario.h`: a mode is a scenario's `motion` object.
- `labs/i4sim/sweeps/standard.json` and `smoke.json`.
- Tests: `kinetra_i4sim_sweep` (7 cases) and `kinetra_i4sim_sweep_end_to_end`.
- The test guide's *Sweeps* section, i4sim's README, `tools/verify/impact.md`, `docs/performance.md`, `docs/roadmap.md` (step 1 done, the time step next), this document and the design index.

### Verification

- `ctest --preset dev -R '(^kinetra_i4sim)|(^kinetra_verify_impact$)'` 225 of 225, no warnings in `dev`.
- The benchmark after the refactor equal to `main`'s in sixteen modes, its 96 event logs byte-identical.
- The standard sweep: 95 s on four threads, 127 s on three, the two equal in all 400 runs but for the times.
- An independent review's two bugs (`--output` and `--compare` on one directory, a thread that cannot start) and two smaller points (`acceleration_change` written with six digits, floors that differ only in case) fixed, with checks.
- The new cases fail as the test plan says; `clang-format`, `check_docs.py`, `check_copies.py`.

### Review notes

See [Review](#review): why runs on threads give one thread's results, how a failed run ends the sweep, and why the benchmark is unchanged.

### Dependencies and merge order

None: Lab only, no Kinetra change and no pointer move.

### Follow-up

The item's next step is the physical time step; the sweep's `--compare` is its check that the default step changes no result ([open points](#open-points)).

## Open points

- The time a sweep takes on the user's desktop, with more cores, is not measured; the budget of 150 s is the cloud machine's.
- `--compare` does not record which sweep file or commit an earlier result came from; a `sweep.json` copy beside `runs.csv` would.
- `1680x960-`, with its 10,000-tick cap, is not in the standard sweep.
