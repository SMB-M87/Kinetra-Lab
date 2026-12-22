# Run records: playing a lab's run again

You drove a lab through an hour of commands and at tick 160 something went wrong. A run record keeps that. It holds the seed, the settings and every command, so the lab can do the whole thing again and stop at the tick you want to see. This page tells how to make one, how to play it, and how it becomes a test.

## Table of contents

- [Record and replay](#record-and-replay)
- [What is in the file](#what-is-in-the-file)
- [How a replay ends](#how-a-replay-ends)
- [A record as a test](#a-record-as-a-test)
- [When behavior changes on purpose](#when-behavior-changes-on-purpose)
- [For each lab](#for-each-lab)

[Diagnostics](Shared-diagnostics) · [Documentation index](Home)

## Record and replay

```sh
./build-dev/kinetra_demo --seed 7 --control-port 0 --record /tmp/run.run
./build-dev/kinetra_demo --replay /tmp/run.run --to 160
```

The first line starts a lab that a program can [drive](Shared-diagnostics-control), and writes down everything it is told. Each line goes to the file at once, so a crash leaves a record that is complete up to the crash. The second line plays it again, without a window, up to tick 160.

```mermaid
flowchart LR
    Agent["A program"] -->|commands| Run["A run"]
    Run -->|"every command,<br/>every frame"| File["The record"]
    File --> Replay["A new run, built<br/>from the record alone"]
    Replay --> Line["The same, or the first<br/>frame that differs"]
    File -->|kept in the repository| Test["A test"]
```

*Takeaway:* one file serves both the person who saw a fault and the test that keeps it from coming back.

A replay takes its seed and settings from the record. Give it a `--seed`, a scenario, a difficulty, a blueprint or `--ups` as well and it refuses, since that would be another run. Besides `--to` it accepts only `--record`, `--log` and `--log-level`, and in Evo `--observe`.

If the port you ask for is taken, the lab stops before it touches the file, so an older record is not lost.

## What is in the file

It is text you can read. This is the start of the one that Demo keeps as a test:

```text
kinetra-run 1 demo 1
seed 7
config scenario terrain
start tick 0 fingerprint 7de89c3f844af4c1
frame 0 tick 0 fingerprint d8ba467a549cd334
command 1 resume
frame 1 tick 1 fingerprint 599c812163f37780
command 2 run-to 150
```

After every frame stands the fingerprint of the whole state. A replay compares it each time, so it does not merely tell you *that* something went differently, but at which frame it began. That is often long before you could see it on the screen.

## How a replay ends

A replay prints one line of JSON with the result:

- `passed`: every frame came out the same. Only then the exit code is 0.
- `diverged`: at some frame the tick or the fingerprint differs, or a command failed.
- `short`: the record ended before the tick you asked for with `--to`.

A record of another lab or of another version of the format is refused before anything runs.

## A record as a test

Put the file in the lab's `tests/records/` and add one line to its `CMakeLists.txt`:

```cmake
kinetra_lab_add_replay(kinetra_demo_control_replay:terrain-7 kinetra_demo labs/demo/tests/records/terrain-7.run 250)
```

That is the name, the program, the record and the tick to reach. Name it `kinetra_<lab>_control_replay:<record>`, so that the [choice of tests by changed files](Tools-verify) finds it. Four labs keep one: `terrain-7` for Demo to tick 250, `hard-11` for Dotio, `1680x960-5` for i4sim to tick 200 and `first-ride` for Skatepark to tick 1200.

These files must keep their line ends on every system, or Windows would read another file than Linux; `.gitattributes` takes care of that for this folder. Both systems replay the same file and must reach the same fingerprints.

## When behavior changes on purpose

You improved how agents avoid each other. Now the old record diverges, as it should. Record it again with the same commands:

```sh
./build-dev/kinetra_demo --replay labs/demo/tests/records/terrain-7.run --record new.run
```

This plays the old commands and writes down the fingerprints of the new version. It reports where it diverged, but counts as success. The output may not be the input file. Look whether the new run is what you meant, then replace the old file. Never edit a record by hand.

## For each lab

Beside the seed, a record holds the words that a lab's own options take: a scenario for Demo, a difficulty for Dotio, a blueprint and the ticks per second for i4sim. Skatepark has none: every ride is in the same park.

i4sim has two particulars. The blueprint is kept as the path you gave, so replay from the folder in which you recorded; when it is not found, the message names the folder it looked in. And `--to` counts the ticks of the whole run, also after a restart, while `run-to` and the answers of the channel count the ticks of the current simulation, which begin at 0 again.

Evo's `--record` makes a film, unless it stands beside `--control-port` or `--replay`; then it writes a record like the others. The record holds all words that founded the world, one `config argument` line each. [Steering Evo](Evo-reference-control#recording-and-replaying) has the details. Evo keeps no record as a test: its runs with every tool and rule are recorded and replayed in one go (`kinetra_evo_record`, `kinetra_evo_control`).

To give a lab records, let its controlled run offer what [record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/record.h) asks for (`RecordedRun`): its target, its clock, a function for one frame, its count of ticks and its fingerprint. The options, the checks and the output are shared. `kinetra_lab_record` tests that shared part, and `kinetra_<lab>_control_record_session` starts the real program, records a session and replays it, on Linux and macOS.
