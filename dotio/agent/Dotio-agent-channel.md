# Steering Dotio from a program

A program can play Dotio by sending it lines of text: walk that way, shoot there, compute thirty steps, tell me what you see. No window is needed. This page lists the commands and the few things you have to know before the results mean anything.

## Table of contents

- [A first conversation](#a-first-conversation)
- [The commands](#the-commands)
- [What it sees](#what-it-sees)
- [Fix the view first](#fix-the-view-first)
- [One life per run](#one-life-per-run)

[An agent that plays Dotio](Dotio-agent) · [Dotio](Dotio) · [Documentation index](Home)

## A first conversation

Start Dotio with a port to listen on, and it waits for commands instead of opening a window:

```sh
kinetra_dotio --seed 42 --difficulty hard --control-port 5000
```

A program that connects could send this:

```text
view 1280 720
go 0.6 -0.8
shoot 3.5 2
step 30
observe
outcome
```

In words: pretend the window is 1280 by 720. Walk to the lower right, and keep walking. Shoot at that point, and keep shooting. Compute thirty updates, which is half a second. What do you see? And is the round over?

The game stands still between the steps, so a slow program has all the time it needs.

## The commands

| Command | What it does |
| --- | --- |
| `go X Y` | Walk in this direction, as with a stick. Both numbers lie between −1 and 1. It keeps walking until the next `go` |
| `shoot X Y` | Aim at this point in the world and fire, until `cease` |
| `cease` | Stop firing |
| `view W H` | The size of the window to pretend |
| `observe` | Answer what there is to see, as JSON |
| `outcome` | Answer whether the first life is over and how it ended |

Dotio also knows the commands [every lab understands](Shared-diagnostics#agent-channel), such as `step`, `inspect` and changing a row of the debug menu.

Numbers are written like `0.6` or `-0.8`. A line with a mistake in it gets `ok:false` as its answer and changes nothing; what you were doing goes on.

These commands end up in the same place as your keys and your mouse. A round played by a program is therefore an ordinary round, and can be recorded and played again like any other.

## What it sees

`observe` answers with:

- **`player`**: place, speed, size, health and mana with their maximum, how fast a shot would fly, and `cooldown`, which is 0 when it can shoot again. `top_speed` is how fast it can walk, and `settle_ticks` how slowly it takes on a new speed;
- **`enemies`**: every active one, with its number, place, speed and [state](Dotio-enemies#the-five-states), whether it stands frozen, how many `hits` it can still take, whether it is `elite`, and whether it is in `sight`, with no wall between you;
- **`gifts`** and **`cages`** within eight cells: the place and size of each, the `kind` of a gift (`mana` or `health`), and whether a cage is `empty`;
- **`ally`**: place, speed, state and health, or null without one;
- **`hunter`**: where an announced [hunter](Dotio-hunter) will enter and in how many `seconds`, else null. Once it is there it is one of the `enemies`, in the state `HUNT`;
- **`arrows`**: place and speed;
- **`walls`**: where a line from the player meets a wall, in eight directions, when that is within two cells;
- **`spots`**: in the same eight directions, the place one cell away, with the number of enemies that can see it (`watchers`). A direction with a wall in between is left out;
- **`round`**: the seconds, the kills and whether it is over.

This is not the same as what a person sees. The program also gets enemies outside the window, and their state, which you can only see in debug mode. On the other hand it knows only the nearest walls and has no map.

All places are measured from one fixed point in the world. The maze [shifts along with the player](Dotio-maze#a-window-that-moves-along), but these numbers do not jump when it does. You can shoot at the place `observe` gave you.

`observe` and `outcome` only look. You may ask as often as you like without changing the round, and they are not kept in its recording.

## Fix the view first

The game brings in enemies just outside the window. Without a window that size is 0 by 0, and then enemies appear at other places than in a real game. So send `view` before anything else, always with the same numbers. Two results at different sizes cannot be compared.

## One life per run

When the player dies, a new life begins at once in the same run, without an end screen. If your program does not look at that moment it might miss it. So Dotio keeps how the *first* life ended, and `outcome` goes on giving that answer: `arrow`, `kamikaze` or `hunter`, with the seconds, the kills and whether the round [counts](Dotio-rounds#which-rounds-count). `round` in `observe` follows the same first life.

The commands are defined in [control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/control.h). Inside a C++ program you do not need a port: `ControlledRun` takes the same lines directly, and the [agent player](Dotio-agent) works that way. `ControlledRun::branch` gives a copy of the round in which you can [try something out](Dotio-agent#looking-ahead).
