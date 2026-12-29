# Finding out what went wrong in a lab

A mover on the factory floor stopped after eleven minutes, and nobody was watching. How do you find out why? Every lab can write down what it does. Most can also be driven step by step by a program, and be played again to the moment where it went wrong; four can hand over their whole state. This page helps you choose among those.

## Table of contents

- [Which one do you need](#which-one-do-you-need)
- [Run log](#run-log)
- [Snapshots](#snapshots)
- [Agent channel](#agent-channel)
- [Run records](#run-records)
- [The inspector trace](#the-inspector-trace)

[Labs](Labs) · [System architecture](Shared-architecture) · [Documentation index](Home)

Subpages: [Run log](Shared-diagnostics-log) · [Driving a run](Shared-diagnostics-control) · [Run records](Shared-diagnostics-records)

## Which one do you need

| Your question | Use | Where it works |
| --- | --- | --- |
| What happened, and in which order? | The run log | Every lab and the launcher |
| Why does this one body do that? | The inspector trace | Demo, Dotio, i4sim |
| What happens if I pause here and change that? | The agent channel | Demo, Dotio, i4sim, Evo, Skatepark |
| It went wrong once: how do I see it again? | A run record | Demo, Dotio, i4sim, Evo, Skatepark |

In a window you can answer the middle two by hand, with the [debug menu](Launcher-overlays-debug) and the inspector. The tools here do the same without a window, so that a script, a test or an AI agent can use them.

```mermaid
flowchart LR
    Run["A run of a lab"] -->|writes lines| Log["Run log"]
    Run -->|one object,<br/>every tick| Trace["Inspector trace"]
    Agent["A program"] -->|"commands: step, set, inspect"| Run
    Run -->|"seed, commands,<br/>fingerprints"| Record["Run record"]
    Record -->|played again| Again["The same run,<br/>to the same tick"]
```

*Takeaway:* the log and the trace tell about a run, the channel steers it, and a record brings it back.

All four rest on the same promise: [a lab with the same seed and the same commands does exactly the same](Labs#determinism). How the channel and the record work in Evo is in [steering Evo](Evo-reference-control), and in Skatepark in [riding from a program](Skatepark-riding#riding-from-a-program).

The step-by-step way to track down a fault is in Kinetra's [troubleshooting as an agent](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench).

## Run log

`--log DIR` makes any lab write what happens to a file in that folder, one line of JSON per event:

```sh
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 4000 --log /tmp/logs
```

Without it no file is written, and only warnings and errors appear in the terminal. If a run without a window crashes, its last thousand events and its state are saved in any case. [Run log](Shared-diagnostics-log) tells what is in it and how to ask for more or less.

## Snapshots

A *snapshot* is the whole state of a lab as text. Load it and the run goes on exactly as if it had never stopped. You will meet one beside the log of a run that crashed. [Driving a run](Shared-diagnostics-control#snapshots) explains what is and what is not in it.

## Agent channel

`--control-port` starts a lab without a window, standing still. A program connects, sends lines such as `step 60` or `inspect 3`, and gets an answer in JSON for each. [Driving a run](Shared-diagnostics-control) has an example.

## Run records

Add `--record FILE` to such a run and all commands are kept, with a fingerprint of the state after each frame. `--replay FILE` plays it again and tells whether everything went the same. [Run records](Shared-diagnostics-records) tells how a fault found this way becomes a test.

## The inspector trace

Say you want to follow one agent in Demo through a doorway: its speed, its route, whom it gives way to, at every tick. In a window you would click it and watch the inspector. The trace writes the same thing to the terminal, one line per tick:

```sh
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 400 --inspect 3
```

Each line is a JSON record with the groups of the inspector. How you name the object differs per lab, and is the same for the trace and the agent channel:

- in **Demo** by the place where an agent has its home, `X,Y`;
- in **Dotio** by `SLOT-GENERATION`. A slot is reused after a death, and the generation tells the new enemy from the old one;
- in **i4sim** by the id of a mover or its number on the floor.

When the object is not there at some tick, its groups are `null`, so the lines keep counting. If you have [switched a system off](Launcher-overlays-debug#switching-systems-off), every record says which. A trace with everything on has no such field.

`--inspect` needs a positive `--ticks`, and Dotio also asks for a `--seed`. A test per lab compares the trace with what the simulation itself reports. The code is `write_inspector_tick` in [inspector_trace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/inspector_trace.h).
