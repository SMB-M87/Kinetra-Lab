# What the labs have in common

A lab is a small program built on the Kinetra engine to try something out: a crowd that avoids itself, a survival game with thinking enemies, a factory floor, a world of artificial creatures, a board game, a ride on a skateboard. There are six in the launcher, and each owns its own rules, its own look and its own tests. This page tells what they have in common, so that you do not have to learn it six times.

## Table of contents

- [Visual overview](#visual-overview)
- [What a player finds in every lab](#what-a-player-finds-in-every-lab)
- [Explain cards](#explain-cards)
- [Shared Lab code](#shared-lab-code)
- [Determinism](#determinism)
- [Build and run](#build-and-run)
- [Verification](#verification)

[Parent guide](Project-overview) · [Documentation index](Home)

Subpages: [Explain cards](Shared-cards) · [Touch and pointer](Shared-controls) · [The three views](Shared-views) · [Look and sound](Shared-look) · [Shared code](Shared-code)

The labs: [Demo](Demo) · [Dotio](Dotio) · [i4sim](I4sim) · [Evo](Evo) · [Reversi](Reversi) · [Skatepark](Skatepark)

## Visual overview

```mermaid
flowchart TD
    Launcher["Launcher"] --> Demo["Demo: terrain and agents"]
    Launcher --> Dotio["Dotio: survival and AI"]
    Launcher --> Factory["i4sim: factory simulation"]
    Launcher --> Evo["Evo: artificial life"]
    Launcher --> Reversi["Reversi: a board game"]
    Launcher --> Skatepark["Skatepark: a ride in 3D"]
    Demo --> Engine["Kinetra, the engine"]
    Dotio --> Engine
    Factory --> Engine
    Evo --> Engine
    Reversi --> Engine
    Skatepark --> Engine
    Demo -.-> Common["A small layer all labs share"]
    Dotio -.-> Common
    Factory -.-> Common
    Evo -.-> Common
    Reversi -.-> Common
    Skatepark -.-> Common
```

*Takeaway:* the labs share the engine and one small layer of habits, and nothing else. A lab never uses another lab's code, except that Evo's school watches Demo, Dotio and i4sim play to learn from them.

What goes where follows from one question: is it a mechanism or a habit? Finding a route around a wall is a mechanism any program could use, so it lives in Kinetra. That Space pauses a running world is a habit of these labs, so it lives in the shared layer. That an enemy gives up after a while is a rule of one game, so it lives in that lab. The [agent guide](Work-agent-guide#lab-boundaries) holds the exact boundaries.

## What a player finds in every lab

Learn these once and they work everywhere:

- **Settings.** The SETTINGS button or Ctrl opens a panel, and the lab stands still while it is open. The rows that labs share stand in the same order everywhere; a lab leaves out those it has no use for ([panels in every lab](Launcher-overlays)).
- **Three views.** In Demo, Dotio, i4sim and Evo, TAB shows the running world in 2D, 2.5D or 3D ([the three views](Shared-views)).
- **Debug mode.** Shift+Ctrl opens a menu that shows what the lab is thinking and lets you change its values while it runs ([debug menu](Launcher-overlays-debug)). In debug mode Space pauses, T takes one step and V slows time down ([time and speed](Launcher-overlays-time)). Reversi and Skatepark have no debug mode.
- **The last ten seconds.** The GIF button or F9 saves what just happened as a small film, in every lab but Skatepark ([saving a GIF](Launcher-overlays-gif)).
- **Help on request.** The `?` button explains whatever you point at ([below](#explain-cards)).
- **Touch.** Every lab can be played with fingers. In Demo, Dotio and Skatepark you steer someone; in Evo and i4sim you only move the camera; in Reversi you tap a square ([touch and pointer](Shared-controls)).
- **A look of its own.** They use one calm style, each with its own accent, and share one switch for flashes and one for sound ([look and sound](Shared-look)).
- **A memory.** A few settings and records survive a restart ([saved data](Shared-saved-data)).

For whoever wants to look inside a run from outside, with a log, a recording or a program that plays, there is [diagnostics](Shared-diagnostics).

## Explain cards

Turn on `?`, rest the pointer on anything on the screen, and a card tells what it is, why it behaves as it does, and what you could try. Nothing ever pops up by itself: no tour, no tips. Help appears only when you ask for it.

The texts are part of each lab's documentation and are compiled into the program, and a test fails when something on the screen has no card. [Explain cards](Shared-cards) tells how they behave and how to write one.

## Shared Lab code

The shared layer is a set of small headers in [labs/shared](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab), included as `"kinetra_lab/input.h"` and so on. Most of them hold a decision rather than an invention: which keys, which rows, in which order. [Shared code](Shared-code) lists what is there by the task you would reach for it.

## Determinism

Start a lab twice with the same seed, settings and commands and exactly the same happens, down to the last bit, on Linux and on Windows. That is what makes a fault repeatable, a recording worth keeping and a comparison between two versions fair. The tests hold on to it by comparing *fingerprints*: one number that sums up the whole state of a run.

Two rules keep it so, and both are easy to break without noticing:

- **Mathematics comes from Kinetra.** A lab's rules take `sin`, `cos`, `exp`, `atan2`, `asin` and every length from Kinetra's `math.h`, never from the standard library, and never use `std::hypot`. The standard versions round differently on Linux and Windows, and one last bit is enough to send a crowd another way. Code that only draws may use them, because no fingerprint reads a picture.
- **Chance comes from the seed.** Every random draw follows from the seed, through Kinetra's `random.h` or a seeded generator. The rules never read a clock, a memory address, `std::rand` or `std::random_device`. That last one only picks a seed when you gave none.

## Build and run

Build from the root of the repository. The [quick start](Project-overview#quick-start) lists what you need first.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/kinetra
```

That starts the [launcher](Launcher). Each lab also has a program of its own, which starts it directly. `--frames` ends it after that many pictures, handy for a quick check:

```sh
./build/kinetra_demo --frames 120
./build/kinetra_dotio --difficulty medium --frames 120
./build/kinetra_i4sim --frames 120
./build/kinetra_evo --seed 1 --frames 120
./build/kinetra_reversi --seed 1 --frames 120
./build/kinetra_skatepark --frames 120
```

## Verification

A lab's rules run without a window, so most tests do too. This builds and tests everything that needs no screen, in `build-headless/`:

```sh
cmake --workflow --preset headless
```

The tests that do draw are under [tests and resources](Project-overview#tests-and-resources), and each lab has a test page of its own.

Some faults in a crowd or a factory show only after a long time. For a comparison that has to hold, run at least 100,000 ticks; the motion benchmark of i4sim takes 1,000,000 by default. Without a window a run does not wait for the clock, so it goes as fast as the machine allows. A tick stands for the same piece of simulated time at every speed. How many ticks a second you reach depends on the machine and the workload; [performance](Shared-performance-measuring) tells how to measure it.
