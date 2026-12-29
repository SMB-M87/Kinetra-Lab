# Steering Evo from a program

A program can run a world of Evo without a window: compute six hundred ticks, turn the food up, drop a piece of wood in a camp, ask how many are alive. The whole conversation can be recorded and played again, frame by frame. This page lists what Evo adds to the commands that every lab understands, and what to know before you rely on it.

## Table of contents

- [A first conversation](#a-first-conversation)
- [The commands](#the-commands)
- [What is refused](#what-is-refused)
- [Recording and replaying](#recording-and-replaying)
- [Observing it](#observing-it)
- [Switching a system off](#switching-a-system-off)
- [In the code](#in-the-code)

[The command line](Evo-reference) · [Evo](Evo) · [Documentation index](Home)

## A first conversation

Give the options that found a world, and a port:

```sh
kinetra_evo --graduates --settle --one-founder --seed 7 --control-port 5000 --record family.run
```

This is ONE LINE, standing still. A program that connects to the port could send:

```text
rule food 2.5
run-to 3600
hand food 1.5 -2
rule hunters 3
step 60
quit
```

In words: let food grow two and a half times as fast. Compute the first minute. Drop food at this point. Let three hunters come at the next nightfall. Compute one more second. Stop. Each line gets an answer in JSON, as on [every lab's port](Shared-diagnostics-control). That page also tells how the port works and which commands all labs share, such as `step`, `resume`, `list` and `outcome`.

## The commands

| Command | What it does |
| --- | --- |
| `rule food S` | Food grows at the share S of the world's own, 0 to 2.5 |
| `rule mutation C` | The chance per weight, 0 to 0.25 |
| `rule hunters N` | The pack of the coming nights, 0 to 8, or `auto` |
| `rule speed X` | 0.125, 0.25, 0.5, 1, 2, 4 or 8 times the usual speed |
| `rule reset` | All four back to what the world began with |
| `hand T X Y` | Use a tool at a point of the world: `food`, `wood`, `stone`, `fire`, `flood`, `drought` or `hunters` |
| `hand move N X Y` | [Put the creature](Evo-hand-move) with number N down at a point of the world |
| `send NAME CODE` | Let a [creature of your own](Evo-schools-and-duels-world#send-a-creature-of-your-own) walk in as a new line; write a space in the name as `_` |
| `documentary on` or `off` | Let the camera [find the story by itself](Evo-playing-cinema), or stop that |

[Changing the rules](Evo-rules) tells what each rule means, and [the hand](Evo-hand) what each tool does. A program has all eight tools, with the same charges as you have. It may give a rule any value within its range, also between two steps of the slider.

`outcome` answers with the number of creatures, hunters, pieces of food and births, and the mean generation. The run counts as ended when no creature lives.

## What is refused

A command is checked before it changes anything. A refused one says why, leaves the world as it was and is not recorded:

- `rule food 2.6` is outside the range;
- `rule hunters 3` in a world without nights;
- `hand wood 0 0` where no camp stands;
- a tool whose charges are used up;
- `hand move` for a creature that is gone, or to a place where it cannot stand;
- `send` in a world that tells the story of one line, as the one above does, or with a code that holds a typing error.

A tool that was accepted is recorded even if it then found no place for its piece, because the search for one may already have used random numbers.

## Recording and replaying

`--record FILE` beside `--control-port` writes a [run record](Shared-diagnostics-records). Without a port the same option [films](Evo-reference#films), as before.

```sh
kinetra_evo --replay family.run              # everything again, with its fingerprints checked
kinetra_evo --replay family.run --to 3000    # up to tick 3000
```

Evo has some twenty options that found a world. The record keeps those words as you typed them, and a replay reads them again. So a file that you named, such as `--load-world open.world`, has to be found under the same path. A creature that you sent in needs no file, because its command holds the whole code. School is held again too, if the run began with one.

Three things to know:

- **`--to` stops at the end of a frame.** At speed x8 a frame has eight ticks, so `--to 300` stops at 304.
- **Every frame costs a fingerprint.** That means writing the whole world as text, about 20 milliseconds for the open world in a debug build. Keep recorded test runs short.
- **An older record of the large world may report `diverged` at tick 0**, with exit code 1. A record of `--one-founder --habitat regions` that does not mention `--carcasses` was made when that world had [no carcasses](Evo-carcasses-and-growth#asking-for-them), and is founded with them today. Add the lines `config argument --carcasses` and `config argument off` after its other `config` lines, and it replays to the same end.

A controlled run and a replay take the options that found a world, and further only `--record`, `--observe`, `--log` and `--log-level`. A replay takes its world from the record and refuses the founding options as well; it adds `--to`.

## Observing it

`--observe DIR` works beside both ([observed runs](Evo-reference-observed)). A replay writes the same files as the session it repeats. So you can record a run now and decide later that you want its family tree.

## Switching a system off

A tick of Evo is a row of seventeen [systems](Evo-creature#in-what-order). Twelve of them have a row under SYSTEMS in the debug menu, and a program can press it. The rows of a section exist only while it is open, so open it first:

```text
do evo.sections.systems
set evo.systems.grow_food off
```

The five without a row are PREPARE TICK, GET TO KNOW, DECAY CARCASSES, WEAR GROUND and ADVANCE CLOCK. Without the first or the last the world would read old lists or stand still. The other three do nothing unless the world has [bonds](Evo-family-and-bonds), [carcasses](Evo-carcasses-and-growth), [a ground that wears](Evo-ground) or [roads](Evo-roads-and-stores). Without DECAY CARCASSES the dead would lie there forever, and without WEAR GROUND no road would fade.

## In the code

[control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/control.h) holds the commands and `ControlledRun`, which plays one frame at a time on the view LAB. The commands go through `Application`, the same as a click does. A new command belongs there too. If the window can do the same thing, let it call `Application::executed` with the same line, so that the log of a window and a record speak one language. `kinetra_evo_control` holds the commands and their refusals, and `kinetra_evo_control_record_session` starts the real program, records a session and replays it.
