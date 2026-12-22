# Driving a lab from a program

A program, for example an AI agent looking for a fault, cannot click and does not want to look at pixels. It can start a lab without a window, let it take exactly sixty steps, ask what mover 3 is doing, change a setting and go on. This page shows how, and explains the snapshot: the whole state of a lab as a piece of text.

## Table of contents

- [A first conversation](#a-first-conversation)
- [Standing still by default](#standing-still-by-default)
- [What each lab offers](#what-each-lab-offers)
- [Snapshots](#snapshots)
- [What is not in a snapshot](#what-is-not-in-a-snapshot)
- [Tests](#tests)

[Diagnostics](Shared-diagnostics) · [Documentation index](Home)

## A first conversation

Start a lab with a port to listen on:

```sh
./build-dev/kinetra_demo --seed 42 --scenario doorway --control-port 0
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/corridor-passing.json --control-port 7400
```

With port 0 the system picks a free one, and the lab prints it: `Control port: N`. The lab listens only on this computer (127.0.0.1). A program connects and sends one command per line:

```text
step 60
inspect 3
list
quit
```

In words: compute sixty ticks. Show me everything about mover 3. Which rows does the debug menu have? Stop. Every command gets one line of JSON back, such as this one for a `step 3`:

```json
{"ok":true,"tick":3,"command":"step","ticks":3}
```

An answer always tells whether it worked and at which tick the run stands. A `step` answers only once its ticks have run, and what you send behind it waits. All commands and answers are in Kinetra's [control](https://github.com/SMB-M87/Kinetra/wiki/Engine-control), which this is built on.

## Standing still by default

A run on a port starts paused. Nothing moves until you say `step N`, `run-to TICK` or `resume`. An agent may think for a minute between two commands without missing anything, and the same commands give the same run, however slow the connection is.

While it waits, the run sleeps and uses no processor. It ends when it receives `quit`.

This works in every build, also one without any window code. A server without a screen will do.

## What each lab offers

A lab hands over what can be steered (`<lab>/control.h`): the rows of its debug menu, its clock, its inspector and its input. The names of the rows are those of the [run log](Shared-diagnostics-log#changes-made-by-hand), and each change is written there too, so a log shows what an agent did just as it shows what a person did.

- **Demo and i4sim** accept input as if from a keyboard and a mouse, such as `input tap space`.
- **Dotio** has commands of its own instead: `go`, `shoot`, `cease` and `view`, and the questions `observe` and `outcome`. Its keys become commands only in the part that draws, which is absent here. [Steering Dotio from a program](Dotio-agent-channel) shows them.
- **Skatepark** has `go`, `hold`, `release` and `restart`, and the question `observe`. [Riding from a program](Skatepark-riding#riding-from-a-program) shows them.
- **Evo** has the commands `rule` and `hand`, for the [four rules of its world](Evo-rules) and the tools of your hand. [Steering Evo from a program](Evo-reference-control) shows them.

You name an object as you do for [`--inspect`](Shared-diagnostics#the-inspector-trace); one function per lab reads both.

## Snapshots

Demo, Dotio, Evo and i4sim can write their whole state as text and be built again from it. The promise is strict: store a run, load it and go on, and every following tick has the same fingerprint as when you had never stopped. It is the actual state, not a recording that has to be played from the start. So to stand at tick one million you do not have to compute the million before it.

The first line says what it is:

```text
kinetra-snapshot 1 <lab> <version> tick <tick> fingerprint <16 hex digits>
```

Loading refuses a snapshot of another lab or another version. It also computes the fingerprint of what it has just built and compares it with the one in that line. A state that was damaged or only half understood is thus never played on.

Each lab counts its own version, the number `snapshot_version` in its `snapshot.h`. When you add something to a lab's state that changes during a run, you must store it as well and raise that number. Forget it, and a restored run slowly drifts away from the original, which is what the tests look for. The same file has the pair `store_snapshot()` and `restored_snapshot()`; the state's text is written with Kinetra's `StateWriter`.

You mostly meet a snapshot beside a [crashed run](Shared-diagnostics-log#when-a-run-crashes).

## What is not in a snapshot

Two kinds of things are left out, because the run does not depend on them:

- **What only shows or explains:** trails, layers, the log of events, the diagnosis of a steering decision, the part of Dotio's maze you have explored.
- **What can be computed again:** Demo's routes and distance fields follow from the terrain, and Dotio's window for chasing enemies follows from the maze and its center.

Is it unclear on which side something falls? Ask whether the next tick reads it before writing it. If so, it belongs in the snapshot.

## Tests

`kinetra_<lab>_control` lets a script talk to each lab directly, in the same program: pause, step, change a row, inspect, run to a tick. `kinetra_lab_control` does it over a real connection. `kinetra_<lab>_control_session` starts the real program with port 0, reads the port it prints, takes one step and quits; it runs on Linux and macOS.
