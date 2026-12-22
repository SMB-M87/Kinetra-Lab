# The run log: a lab's diary

A run log is the diary of a lab: when it started and with what, which mover got stuck at which tick, what you changed in the debug menu, how it ended. You ask for it with one option, and you can read it by eye or with any tool that understands JSON.

## Table of contents

- [Asking for one](#asking-for-one)
- [Reading a line](#reading-a-line)
- [What is written](#what-is-written)
- [More or less of it](#more-or-less-of-it)
- [When a run crashes](#when-a-run-crashes)
- [Changes made by hand](#changes-made-by-hand)
- [Writing to it from code](#writing-to-it-from-code)

[Diagnostics](Shared-diagnostics) · [Documentation index](Home)

## Asking for one

```sh
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 4000 --log /tmp/logs
./build-dev/kinetra_evo --seconds 600 --settle --observe /tmp/meadow --log data --log-level evo=debug
```

`--log DIR` makes a new file in that folder, and the folder too if it is missing. The file is named after the lab, the seed and the time in UTC: `i4sim-42-20261221-101500.jsonl`. Start two runs in the same second and the second gets `-2`.

`--log data` is short for the `logs` folder in the normal [data folder](Shared-saved-data#where-it-is). It ignores `--data`. If you really have a folder called `data` here, write `./data`.

## Reading a line

```json
{"tick":3,"frame":0,"level":"debug","category":"i4sim.events","message":"contact","fields":{"movers":"1,2"}}
```

At the third tick movers 1 and 2 touched. The keys are always these six, in this order:

- `tick` is the moment in the simulation, 0 before the first. In a window Demo and Dotio go on counting when you restart, while in i4sim and Evo a restart begins at 0 again.
- `frame` counts pictures, and is 0 without a window.
- `level` says how much it matters: `error`, `warn`, `info`, `debug` or `trace`.
- `category` says who wrote it: the lab, a dot, and the part.
- `message` is what happened, in a fixed word you can search for; the details are in `fields`.

## What is written

Every lab and the launcher write the beginning, the options that shape the run, and without a window also the end (`<lab>.run`). Each lab started in a window writes its settings and its seed (`<lab>.session`). The engine adds warnings about the window and the timing (`runtime.window`, `runtime.pacer`). Beyond that:

| Category | What it tells |
| --- | --- |
| `i4sim.events` | Who passes whom, contacts, movers that are stuck, making way, right of way, safety stops |
| `evo.observatory` | With `--observe`, every event of a tribe; at `debug` also every observation |
| `evo.command` | In a window: each use of the [hand](Evo-hand) and each [changed rule](Evo-rules), as the command a program would send |
| `evo.world` | That the rift opened, and with how many hits |
| `demo.inspect`, `dotio.inspect` | With `--inspect`, when the object appears and disappears |
| `debug.swap` | What was changed in the debug menu ([below](#changes-made-by-hand)) |

## More or less of it

The normal level is `info`. `--log-level debug` asks for more everywhere, and `--log-level evo=debug` only for the category `evo` and everything below it. You may repeat the option; the longest name that fits wins. A misspelled category form is refused before the run starts.

One category costs memory. i4sim keeps its events for the whole run, and does so only when `i4sim.events` is at `info` or lower. For a run of many millions of ticks, switch them off with `--log-level i4sim.events=off`.

A record that nobody asked for costs one comparison and is never put into words. So you may leave log calls in the code. What a log that is *on* costs you can measure: `kinetra_bench run … --log DIR` writes one per run, for i4sim ([bench](Tools-bench)).

## When a run crashes

You rarely have the log on when something breaks. Therefore every run keeps its last 1,000 records in memory.

```mermaid
flowchart LR
    Program["The program"] --> Log["The log"]
    Log -->|"--log DIR"| File["A file per run"]
    Log -->|warnings, errors| Terminal["The terminal"]
    Log --> Ring["The last 1,000<br/>records, in memory"]
    Ring -->|a tick fails| Fault["The ring as a file,<br/>and a snapshot"]
```

*Takeaway:* a file only when you ask, but a run without a window that fails always leaves its last records and its state behind.

When a tick fails, two files appear beside the log, or in the data folder's `logs` when there is no log. The one ending in `.fault.jsonl` holds those records, and as the last one the error itself. The one ending in `.snapshot.txt` is the lab's [state](Shared-diagnostics-control#snapshots) at the moment of the error. The log names both, and the run then ends as it would have.

This works in runs without a window: `kinetra_i4sim --ticks`, `kinetra_evo --seconds`, and Demo and Dotio with `--ticks N --inspect`. The code is `kinetra_lab::guarded_tick()`, which you put around the tick of a new one.

## Changes made by hand

You played for ten minutes in debug mode, changed five values, and then it went wrong. Which five? Each change through a row of the debug menu is a `swap` record, with the old and the new value and the tick from which it counts.

For that each row needs a name that does not change: `<lab>.<section>.<name>`, such as `dotio.systems.move_enemies`. It follows from where the row stands and what it is called (`kinetra_lab::name_rows()`). The [agent channel](Shared-diagnostics-control) uses the same names. A test per lab walks through every section and checks that each name is valid and used once.

A new difficulty in Dotio is no row, but a new session, so you find it as a `started` record of `dotio.session`.

## Writing to it from code

There is no global log. The program owns one (`kinetra_lab::RunLog` in [run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h)) and passes it on by reference: to the window, to the launcher, and through that to each session. Two runs in one program can thus never write into each other's diary, and a test can give a log of its own and read what was written. The log itself, its levels and the form of a line are Kinetra's (`kinetra::Log`).
