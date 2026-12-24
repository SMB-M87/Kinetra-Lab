# One seed, one run: how Dotio repeats a round

Start Dotio twice with the same seed, press the same keys at the same moments, and you get exactly the same round: every arrow, every enemy, every death. The replay, the killcam and most tests rest on this. This page tells how the game keeps time, in which order things happen, and what it takes to keep that promise.

## Table of contents

- [Frames and updates](#frames-and-updates)
- [The order within an update](#the-order-within-an-update)
- [Chance that repeats itself](#chance-that-repeats-itself)
- [A fingerprint and a snapshot](#a-fingerprint-and-a-snapshot)
- [Two units of length](#two-units-of-length)

[Dotio](Dotio) · [Documentation index](Home)

## Frames and updates

Your screen shows a number of pictures per second, called *frames*, and how many depends on your computer. The world of Dotio does not care. It moves in steps of one sixtieth of a second, called *updates*. In each frame the game looks how much time has passed and computes as many updates as fit in it. That can be none, one or several.

So a fast computer shows smoother motion, but not a faster game. To make it smooth, the picture is drawn somewhere *between* the last two updates, wherever the clock happens to be. [Drawing between ticks](Shared-architecture-frame#drawing-between-ticks) tells how all labs do this.

Slow motion uses the same idea. At a quarter of the speed the game does not take smaller steps; it takes the same steps less often. A slowed-down round therefore passes through exactly the same states as one at full speed, and your own movement slows down along with everything else.

## The order within an update

Within an update everything has a fixed place:

```mermaid
flowchart TD
    A["You move, and the maze<br/>shifts along if needed"] --> B["You shoot"]
    B --> C["Every third update:<br/>enemies look, decide and plan"]
    C --> D["Enemies move"]
    D --> E["Crates move, then<br/>you take gifts"]
    E --> F["Your shots fly and hit"]
    F --> G["Arrows fly and hit"]
```

*Takeaway:* moving happens 60 times per second and deciding 20 times, always in this order and on a single thread.

Your ally decides and moves together with the enemies. They decide less often than they move because looking and planning is the expensive part, and nobody notices a twentieth of a second.

The order is written down in one place, the type `GameTick` in [tick.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/frame/tick.h). It is a list of steps for Kinetra's `Pipeline`, and the list *is* the order. You can switch single steps off in the debug menu, for instance to let the arrows hang in the air.

One frame, with its input and all updates in it, is one call: `Application::run_frame`. It gets everything the world needs to know about that frame: the keys, the size of the window and the number of updates. The killcam and the replay make the same call again with the same values. A frame in which no update fits, as happens on a fast screen, changes no enemy: only updates do. If you add something that changes the world, it has to happen in there. Anything outside that call is missing when the round is played again.

## Chance that repeats itself

A computer's random numbers are computed from a starting number, the seed, so the same seed gives the same row of numbers. Two things can still go wrong, and Dotio guards against both.

**One feature disturbs another.** If everything drew from the same row, an enemy that wanders a bit longer would change where the next enemy appears. So there are separate rows, all from the same seed: for new enemies, for wandering, for the enemies' behavior, for finding places, for the [group hunt](Dotio-pursuit), for [dropped gifts](Dotio-gifts), for the ally, for elites and for [the hunter](Dotio-hunter). If you add a new kind of chance, give it a row of its own.

**Another computer draws differently.** The ready-made distributions of the C++ library are not the same with every compiler. Dotio takes the raw numbers and turns them into what it needs with Kinetra's own functions. The [determinism rules](Labs#determinism) hold this and more for all labs.

Besides chance, order matters. Whenever enemies are handled one by one, it is in the order of their fixed slots, never of their addresses in memory, because addresses are different each time the program runs.

## A fingerprint and a snapshot

How do you know that two rounds are the same? By comparing a **fingerprint**: one number computed from everything that decides how the round goes on. Tests keep the fingerprints of a few recorded rounds and check them on Linux and on Windows. If you change how enemies think, they no longer match. That is not wrong, but it does make you say aloud that the game has changed.

A **snapshot** goes further. It is the whole state of a round as text, from which the round can continue as if nothing had happened. When it is restored, the fingerprint is computed again and compared; if it differs, the snapshot is refused. The [killcam](Dotio-killcam) uses this to jump back a few seconds.

The agent player that [looks ahead](Dotio-agent#looking-ahead) needs more than a hundred copies for each second it plays, and text is too slow for that. `Application::copy` copies the round in memory instead, in 0.04 milliseconds.

A snapshot only works if it is complete. If you give a part of the world a new value that changes during play, that part must store it as well, and `copy` must take it along. When you forget, a test fails: it lets the original and the restored round run on side by side and compares everything. [Snapshots](Shared-diagnostics#snapshots) explains how the labs share this.

## Two units of length

Reading the code you meet two sizes for the same distance. The rules of the game still use the pixels of the original: a cell is 100 wide, y points down and speeds are per update. Everything on Kinetra's side, such as the camera, the drawing and the pointer, uses *world units*: a cell is 4 wide and y points up.

`to_world` and `from_world` in [application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/application.h) are the only two places where one becomes the other. Both kinds are stored in the same type, so the compiler will not warn you when you mix them. The name of the variable has to say which one it is. And because y points down in the rules, turning by a positive angle is clockwise on the screen.
