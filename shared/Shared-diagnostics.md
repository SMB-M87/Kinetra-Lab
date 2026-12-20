# Diagnostics

How a Lab run is watched and driven from outside: its log, the snapshot of its state, the agent channel, and the record that replays a run to a tick. The mechanisms are Kinetra's (`kinetra::Log`, `kinetra::Snapshot`, `kinetra::ControlInterpreter`, `kinetra::RunRecord`); the options, files and each lab's part are Lab's, in [labs/shared](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab). How to read what a run did, step by step, is Kinetra's [troubleshooting as an agent](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench).

## Table of contents

- [Run log](#run-log)
- [Snapshots](#snapshots)
- [Agent channel](#agent-channel)
- [Run records](#run-records)
- [The inspector trace](#the-inspector-trace)

[Labs](Labs) · [System architecture](Shared-architecture) · [Documentation index](Home)

## Run log

Every Lab executable (`kinetra`, `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) keeps a log of its run by level and category ([SMB-M87/Kinetra#402](https://github.com/SMB-M87/Kinetra/issues/402)): the log, its levels, sinks and record format are Kinetra's `kinetra::Log` ([log.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/log.h)); the options, the file and its folder are Lab's `kinetra_lab::RunLog` ([run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h)).

```sh
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 4000 --log /tmp/logs
./build-dev/kinetra_evo --seconds 600 --settle --observe /tmp/meadow --log data --log-level evo=debug
```

| Option | Effect |
| --- | --- |
| `--log DIR` | Writes the run's records as JSON lines to a new file in `DIR`, made if missing: `<lab>-<seed>-<YYYYMMDD-HHMMSS>.jsonl` (UTC, `-2`, `-3`, ... when two runs start in the same second). `--log data` writes to `logs` in the default [data folder](Shared-saved-data#the-runs-store), not in `--data`'s folder; `./data` names a folder `data` |
| `--log-level LEVEL` | The level of every category without its own: `off`, `error`, `warn`, `info` (the default), `debug` or `trace` |
| `--log-level CATEGORY=LEVEL` | The level of a category and those below it: `i4sim=debug` covers `i4sim.events`; repeatable, the longest matching category wins. A malformed category is refused before the run starts |

```mermaid
flowchart LR
    Program["the program: owns RunLog"] -->|"kinetra::Log &"| Users["Runtime, sessions, Observatory, bench runs"]
    Users --> Log["kinetra::Log: levels by category"]
    Log -->|"--log DIR"| File["lab-seed-time.jsonl"]
    Log -->|warn and error| Stderr["standard error, readable lines"]
    Log --> Ring["ring of the last 1000 records"]
    Ring -->|"a tick throws: guarded_tick()"| Fault["stem.fault.jsonl and stem.snapshot.txt"]
```

*Takeaway:* one log per run, owned by the program and passed down by reference; a file only with `--log`, and a fault leaves the last records and the state behind either way.

- **Off by default.** Without `--log` the run writes no file; warnings and errors go to the standard error as readable lines, as before, unless `--log-level` sets their category to `error` or `off`. A record below the levels costs one comparison and is never formatted (D7).
- **One record per line**, with the keys `tick`, `frame`, `level`, `category`, `message` and `fields` in that order; `tick` is the simulation's tick where a headless run has one (the tick an event carries), 0 before the first. In a window, each lab session sets it every frame to the ticks it has run, before the frame's input acts, and `frame` to the session's frame count (`kinetra_lab::Session::log_time()`): Demo and Dotio count the ticks the session has run, which go on counting across a RESTART, while i4sim and Evo give their simulation's tick, which starts at 0 again; the launcher gives every lab session the log (`launcher::attach_log()`).
- **Categories.** `<lab>.run` (`demo`, `dotio`, `i4sim`, `evo`, `launcher`): `started` with the seed and the file, `configuration` with the options that shape the run (the mode, scenario, difficulty, blueprint, habitat, seconds or ticks), and `ended` in a headless run. `<lab>.session`: `started` for every lab session a window starts, with its configuration and seed. `runtime.window` and `runtime.pacer`: the runtime's warnings. `debug.swap`: in a window, every change made through a debug menu's row, at the tick it takes effect before (swaps, below). A lab's own events:

| Category | Level | What |
| --- | --- | --- |
| `i4sim.events` | info | Every event of the simulation's event log (passing, contact, stall, MAKE WAY, right of way, SAFETY STOP) at its tick, the kind as the message and its movers, plan, end and stall reason as fields (`i4sim::log_entry()`); `--ticks` turns the event log on only when this category is at `info` or below, and the events then stay in memory for the whole run (the simulation's event log is never cleared): for a run of many millions of ticks, `--log-level i4sim.events=off` keeps it off. The windowed session logs them the same way after each frame, and records them only while this category is on |
| `evo.observatory` | info, debug | With `--observe DIR`, every line of the observatory's `events.jsonl` again (its kind, tribe, school and craft), and each observation at `debug`; the observatory's files stay as they are |
| `evo.world` | info | The rift's opening, with its hits and useful wedges; in a window too, again after a RESTART whose world opens it |
| `demo.inspect`, `dotio.inspect` | info | With `--inspect`: whether the agent or enemy is there at the first tick (`agent present`, `agent absent`, `enemy present`, `enemy absent`), then each change, once, not every tick |

- **Never global.** The program owns its `RunLog` and passes `kinetra::Log &` down: to `kinetra::Runtime`, to `launcher::Options::log`, to `evo::Observatory`, and in the bench to i4sim's `MotionRunOptions::log`.
- **Swaps in the log.** Every row of every lab's debug menu has an id, `<lab>.<section>.<name>` (`kinetra::DebugEntry::id`), which `kinetra_lab::name_rows()` derives from the row's place and label: `demo.sections.motion` for a section heading, `dotio.commands.reset_parameters` below the sections, `dotio.systems.move_enemies` in a section, `demo.motion.avoidance.reciprocal` for a list's value. A session wraps the rows a click acts on with `kinetra::log_swaps()` (`kinetra_lab::Session::logged()`), so RESET PARAMETERS, a layer, a list's pick and a system switched off each write a `swap` record: its `id`, `label`, `op`, and the `old` and `new` value ([Kinetra's swap record](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/debug_steer.h)). A difficulty is no row: a new one starts a session, which `dotio.session` `started` names. A test per lab walks every section and list and requires every id to be valid and unique (`kinetra_lab::testing::menu_ids()`).
- **A fault leaves the state behind** (SMB-M87/Kinetra#426). A `RunLog` keeps its last 1000 records in a ring; when a tick of a headless run throws (`kinetra_lab::guarded_tick()`, `kinetra_evo --seconds`, `kinetra_i4sim --ticks`, and the `--ticks N --inspect` runs of `kinetra_demo` and `kinetra_dotio`), `RunLog::write_fault()` writes `<run file stem>.fault.jsonl` (the ring, then a `simulation.fault` error record with the exception's text) and `<run file stem>.snapshot.txt` (the lab's [snapshot](#snapshots) as the throw left it) beside the run's file, or in the data folder's `logs` without `--log`, and an `<lab>.run` `fault` error record names both; the exception then ends the run as before.
- **The bench.** `kinetra_bench run ... --log DIR` writes each run's log for a lab whose adapter takes one (i4sim), to measure what a log turned on costs ([bench](Tools-bench#use)).

## Snapshots

Every lab's state keeps Kinetra's snapshot contract (`kinetra::Snapshot`, [workbench](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench#fingerprints-and-snapshots)): `fingerprint()`, `store()` and `restored()`, so that store, restore and run on gives the same fingerprints as running on. A snapshot's first line is `kinetra-snapshot 1 <lab> <version> tick <tick> fingerprint <16 hex>`; the lab's `restored_snapshot()` refuses another lab, another version, or a restored state whose fingerprint is not the header's. Each lab stores its whole state, never a replay: what each part changes while it runs, in Kinetra's state text (`kinetra::StateWriter`, one tagged line of exact numbers per record), and the engine's mechanisms a lab holds store their own (`store_state()`, `restore_state()`). What only shows or diagnoses (trails, layers, Dotio's selection and explored map, i4sim's event log and steering diagnosis, Demo's steering record and passing events, Dotio's pursuit group) is not stored, nor what each tick refills before it reads it.

| Lab | Snapshot | Stored as |
| --- | --- | --- |
| Evo | `evo` 1, `evo::store_snapshot()` | the header line, then `World::store()`: the whole world |
| Demo | `demo` 1, `demo::store_snapshot()` | the header line, then `Simulation::store()`: `demo-state 1`, the length scale and seed it is built from, then the tuning, the settings, the view the terrain last streamed for, the systems, every body with its world slot, the terrain, the population, the player's walk, the selection, the flow fields' raster, the showcase and the passing plans, and `end`; navigation and the flow fields' distances are rebuilt from the stored raster |
| Dotio | `dotio` 1, `dotio::store_snapshot()` | the header line, then `Application::store()`: the seed and the ticks, the systems, the phase of the every-third-tick decision, the run clock, then `Simulation::store()`: `dotio-state 1`, the seed, the balance, the run's counts, the resident window, the health trace and the last round's end, the five random engines, the player and its ghost, every enemy, the grid, the crates, the projectiles, the passing plans and the pursuit planner, and `end`; the pursuit search's window is rebuilt from the grid at its stored center and revision |
| i4sim | `i4sim` 2, `i4sim::store_snapshot()` | the header line, then `Simulation::store()`: `i4sim-state 2`, the seed, the blueprint, the motion settings, then the state of the run, the clock, the heatmap, every mover, the traffic, the passing plans, the production with its random engine, the motion systems, the shuttle, the stalls, the waiting and make-way, and `end` |

## Agent channel

A program drives a lab without pixels through Kinetra's agent channel ([Control](https://github.com/SMB-M87/Kinetra/wiki/Engine-control), SMB-M87/Kinetra#425): one command per line, one JSON line per answer, over a socket on 127.0.0.1. The commands and the answer's keys are written once, in the table of `kinetra::ControlInterpreter` ([interpreter.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/control/interpreter.h)).

```bash
./build-dev/kinetra_demo --seed 42 --scenario doorway --control-port 0    # prints "Control port: N" on stderr
./build-dev/kinetra_dotio --seed 42 --control-port 7400
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/corridor-passing.json --control-port 7400
```

- **Without a window, paused.** `--control-port N` runs the lab without a window (in every build, the `headless` preset included) and starts paused: nothing ticks until the agent sends `step N`, `run-to TICK` or `resume`. Each frame serves the socket and then runs the ticks the time control lets it; while nothing is due the run waits on the socket instead of spinning. It ends on `quit`. Port 0 lets the system choose; the run prints the port it listens on.
- **Each lab's part** is `<lab>/control.h`: a `ControlledRun` that fills a `kinetra::ControlTarget` with the lab's debug rows (by the ids above, each change a `swap` record), its `TimeControl`, its tick, its inspector and a `kinetra::SyntheticInput` its frame reads (Demo, i4sim; Dotio's run without a window takes no input, because its keys become commands in its presentation layer: it takes those commands as its own channel commands instead, `go`, `shoot`, `cease` and `view`, with the query `observe` and the round's `outcome`, in [Dotio's agent channel](Dotio#the-agent-channel)). It also gives the run's ticks and fingerprint after each frame, which a [record](#run-records) keeps. Evo joins with step 7 of [the plan](https://github.com/SMB-M87/Kinetra/pull/422).
- **One `--inspect` syntax.** `inspect OBJECT` names an object in the words `--inspect OBJECT` takes: Demo `X,Y` (an agent's home), Dotio `SLOT-GENERATION`, i4sim a mover's id or index; one function per lab reads both.
- **Tests.** A scripted session per lab (`kinetra_<lab>_control`) pauses, steps, sets a row, inspects and runs to a tick through the C++ API; `kinetra_lab_control` drives `run_controlled()` over a real socket. `kinetra_<lab>_control_session` starts each executable with `--control-port 0`, reads its port, sends `step 1` and `quit` over the socket and checks both answers and exit 0 (`labs/shared/tests/control_session.py`; Linux and macOS, like Lab's other Python tests).

## Run records

A run an agent drives over the [agent channel](#agent-channel) can be kept and played again to the tick where it went wrong ([SMB-M87/Kinetra#427](https://github.com/SMB-M87/Kinetra/issues/427), #1114). The record's format, the recorder and the replay are Kinetra's ([run records and replay](https://github.com/SMB-M87/Kinetra/wiki/Engine-control#run-records-and-replay)): text lines with the seed, the `config` that builds the run, and frame by frame the commands that changed it and the tick and fingerprint each frame reached. The flags, the files and each lab's part are Lab's, in [record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/record.h).

```bash
./build-dev/kinetra_demo --seed 7 --control-port 0 --record /tmp/run.run         # drive it, then quit
./build-dev/kinetra_demo --replay /tmp/run.run --to 160                          # one JSON line on stdout
./build-dev/kinetra_demo --replay labs/demo/tests/records/terrain-7.run --record new.run   # record afresh
```

```mermaid
flowchart LR
    Agent["agent over the socket"] -->|"--control-port --record FILE"| Run["ControlledRun"]
    Run -->|"each command, each frame"| File["FILE: kinetra-run 1 lab 1"]
    File -->|"--replay FILE --to TICK"| Replay["a new ControlledRun<br/>from the record's seed and config"]
    Replay --> Line["{replay: passed, diverged or short}"]
    File -->|"committed under tests/records"| Test["kinetra_lab_add_replay: a CTest case"]
```

*Takeaway:* one file serves the agent that saw a fault and the test that keeps it found; the replay builds the run from the record alone.

| Option | Effect |
| --- | --- |
| `--record FILE` | With `--control-port`: write the run's record to `FILE` as the run goes, each line flushed, so a crash leaves it behind. The port is bound first, so a port that is taken leaves an old record as it was |
| `--replay FILE` | Without a window or a port: build the run from the record's seed and configuration, replay every frame and print one JSON line on the standard output; exit 0 only when the replay passed. It takes only `--to`, `--record`, `--log` and `--log-level`; a `--seed`, scenario, difficulty, blueprint or `--ups` beside it is refused, as is a record of another lab or version |
| `--to TICK` | With `--replay`: stop at the first frame that reaches `TICK`; past the record's last tick the replay is `short` and exits 1 |
| `--replay IN --record OUT` | Record the replay afresh: the same commands, the fingerprints this build gives. A divergence is reported but exits 0, and `OUT` must not be `IN` |

- **What each lab records** (R9 of SMB-M87/Kinetra#580): the kind and version `demo` 1, `dotio` 1, `i4sim` 1 (`<lab>::record_kind`, `record_version` in `<lab>/control.h`), and as `config` the words its flags take: Demo `scenario` (`demo::scenario_name()`), Dotio `difficulty` (`dotio::difficulty_word()`), i4sim `blueprint`, the path as given, and `ups`. A relative blueprint is read from the current directory, so replay from the directory the run was recorded in (the source root, for the committed record); a replay that cannot find it names the directory it looked in.
- **i4sim's ticks.** `--to TICK` counts the run's ticks, which only rise: a restart (`input tap r`, or a showcase that repeats) builds a new simulation at tick 0, and `ControlledRun::ticks()` adds its ticks on top. `run-to` and the channel's answers keep counting the simulation's own tick.
- **The shared part.** A lab's `ControlledRun` offers `target()`, `time()`, `frame()`, `ticks()`, `fingerprint()` and `quit_flag()` (the `RecordedRun` concept); `control_and_record()` serves the channel and records, `replay_and_report()` replays, prints the line and gives the exit code; `check_record_options()` refuses the combinations above and `read_record()` another lab or version. Each main adds only how its run is built from the record's `config` lines.
- **A record as a test.** `kinetra_lab_add_replay(<name> <target> <record> <tick>)` in `labs/CMakeLists.txt` runs `<target> --replay <record> --to <tick>` from the source root and passes on exit 0. Each lab keeps one: `labs/demo/tests/records/terrain-7.run` to tick 250, `labs/dotio/tests/records/hard-11.run` and `labs/i4sim/tests/records/1680x960-5.run` to tick 200, a few hundred frames each, kept with `text eol=lf` so Linux and Windows CI replay the same file. Name the test `kinetra_<lab>_control_replay:<record>`, under the control rows of `tools/verify/impact.md`. When a lab's behaviour changes on purpose, record it afresh with `--replay … --record new.run` and replace the file; never edit a record by hand.
- **A recorded session.** `kinetra_lab_add_record_session` runs `labs/shared/tests/record_session.py`: it starts the lab with `--control-port 0 --record`, sends a session of `step` and `run-to` commands (a `resume` before `run-to N` would race the run past N) and `quit`, then replays the record to a tick and to its end (`kinetra_<lab>_control_record_session`; `:slow` at 30 ticks per second, below the frame rate, and i4sim's `:slow-restart` across a restart; Linux and macOS, like the control session). `kinetra_lab_record` tests the shared helpers: record, replay, record afresh, a changed run that fails, and the refusals.
- **Evo** has no flags yet, since `--record FILE.gif` is its film: step 7 of [the plan](https://github.com/SMB-M87/Kinetra/pull/422) (#993) settles the name. Its recorded run is a C++ test, `kinetra_evo_record`: a world from a seed, recorded tick by tick, replayed through `kinetra::replay` without an interpreter.

## The inspector trace

`--inspect OBJECT` with `--ticks N` (Demo, Dotio, i4sim) writes one JSON record per completed tick (`kinetra_lab::write_inspector_tick`, [inspector_trace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/inspector_trace.h)): the inspector's groups of the object, null groups for an object absent at that tick, and, while a system of the tick is off, `"systems off"` with the labels of those systems in tick order ([switching systems off](Launcher-overlays#switching-systems-off)); a record of a run with every system on has no such field. The values of `--inspect`, `--ticks` and `--seed` are read whole (`number_argument`), and the error names the value. Each lab's `*_inspector_trace` test runs the executable and compares the trace with its test program's oracle.
