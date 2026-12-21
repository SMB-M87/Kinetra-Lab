# Running i4sim from the command line

You can start i4sim on one particular floor, let it compute hours of factory time without opening a window, hand it to a program that plays, or replay a run that was recorded. This page shows the four ways and the options that go with each.

## Table of contents

- [In a window](#in-a-window)
- [Without a window](#without-a-window)
- [Driven by a program](#driven-by-a-program)
- [Replaying a recorded run](#replaying-a-recorded-run)
- [What stays the same](#what-stays-the-same)

[i4sim](I4sim) · [Documentation index](Home)

## In a window

Build as in the [quick start](Project-overview#quick-start) and run from the repository's root:

```sh
./build/kinetra --variant i4sim
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run --ups 200
```

The first line opens i4sim inside the launcher. The second skips the blueprint screen, loads one floor and starts it at once.

| Option | Effect |
| --- | --- |
| `--blueprint FILE` | Loads this floor and applies its `scenario`, if it has one |
| `--blueprints DIR` | Shows the floors of another folder on the blueprint screen |
| `--run` | Starts every blueprint running instead of waiting for RUN |
| `--ups N` | Ticks per second, from 1 to 1,000,000 |
| `--frames N` | Stops after N frames, for tests |
| `--data DIR` or `--data memory` | Keeps your settings in that folder, or keeps nothing ([saved data](Shared-saved-data)) |

The floors live in a folder `i4sim-blueprints/` beside the program, which the build puts there. Keep it there when you move the program.

## Without a window

To compare two policies you want hours of factory time, and you do not want to watch them. With `--ticks` i4sim opens no window and runs as fast as the computer allows:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json \
    --ticks 1000000 --seed 42 --output /tmp/i4sim-results
```

A million ticks of 5 milliseconds are 5,000 simulated seconds, almost 84 minutes. The run ends earlier if the blueprint's own time cap comes first. `--ticks` accepts at most 100,000,000.

| Option | Effect |
| --- | --- |
| `--ticks N` | Runs up to N ticks; needs `--blueprint` |
| `--output DIR` | Writes the results as `summary.json` in this folder ([the summary file](I4sim-run-report#the-summary-file)) |
| `--inspect MOVER` | Writes what the inspector knows of one mover, one line of JSON per tick |

A mover is named by its id, such as `APM4220_1`, or by its number in the fleet.

If the results cannot be written, the program stops with `Cannot write simulation summary`, the folder and the reason. It does not pretend to have succeeded.

This mode needs neither SDL nor OpenGL. It also builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`, on a server without graphics.

To run many seeds and get a verdict instead of one result, use an [experiment](I4sim-tests-experiments).

## Driven by a program

With `--control-port N` the factory runs without a window and waits, paused, for commands on a local port. An AI agent or a script can then step it, select a mover, break something and read back what happened. It drives the same controller as your mouse and keyboard, so it can do what a player can.

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/1680x960+.json --control-port 7000
```

It needs `--blueprint`. The [agent channel](Shared-diagnostics#agent-channel) describes the commands that every lab understands. i4sim adds `disrupt`, which breaks and repairs things ([scripting a disruption](I4sim-disruptions#scripting-a-disruption)).

## Replaying a recorded run

Add `--record FILE` to a run with a control port, and i4sim writes down each command with the tick at which it was given. Afterward it can play the run again without the program that drove it:

```sh
./build/kinetra_i4sim --replay factory.run --to 200
```

The replay takes the blueprint, the seed and the rate from the record, so you cannot give them again. It stops at the tick you name with `--to`, or at the end, and prints one line of JSON. [Run records](Shared-diagnostics#run-records) explains the file.

## What stays the same

`--seed N` works in every mode except a replay. The default is 42. It decides which products are ordered and in which sequence, and it is the only chance in the simulation: the same floor, seed, settings and commands give the same run, tick for tick, with a window and without.
