# Letting the frame time choose how many riders WATCH shows

A fast computer may have time for eight riders, while a slow phone struggles with four. The kind of device does not tell you which of the two you have. So you can ask the lab to measure while you watch, and to show more or fewer riders by what it finds. This page tells how to turn that on, how the lab decides, and how a rider comes or goes without popping up in front of you.

It is a trial. It is off unless you ask for it, and neither the limits below nor whether it becomes the default is settled.

## Table of contents

- [Try it](#try-it)
- [When the number changes](#when-the-number-changes)
- [Late, or room to spare](#late-or-room-to-spare)
- [How a rider comes or goes](#how-a-rider-comes-or-goes)
- [Together with DETAIL](#together-with-detail)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Watching the riders](Skatepark-watch) · [Keeping the skatepark fast enough](Skatepark-look-speed) · [Documentation index](Home)

## Try it

```sh
./build-graphics/kinetra_skatepark --watch --riders auto --log-level info
```

WATCH opens with four riders, as always. When your device has room, the strip goes from "1 of 4" to "1 of 8" after some seconds. The log then has a line `skatepark.watch riders` with the number before and after.

Without `--watch` you begin in your own ride, and the option holds once you open WATCH. Pick a number under RIDERS, even the one that is already there, and the lab leaves it alone until you start the program again.

## When the number changes

The lab looks at 2 seconds of frames at a time, a *window*. One hitch changes nothing, because three windows in a row have to say the same:

```mermaid
flowchart TD
    Window["2 seconds of frames"] --> Late{"Too many late,<br/>3 times in a row?"}
    Late -->|no| Room{"Room to spare,<br/>3 times in a row?"}
    Room -->|yes| More["One step up:<br/>2, 4, 8"]
    Room -->|no| Stay["Keep the number"]
    Late -->|yes| Two{"Already at 2?"}
    Two -->|no| Fewer["One step down,<br/>and remember that<br/>this was too much"]
    Two -->|yes| Helped{"Clearly faster<br/>than before?"}
    Helped -->|yes| Stay
    Helped -->|no| Back["Back to 4,<br/>and stop measuring"]
```

*Takeaway:* going up needs proof of room, and going down is undone when it did not help.

A number that was too much gets one more try after a minute. If it is too much again, it is not tried any more until WATCH opens anew or DETAIL changes. Otherwise the riders would keep coming and going.

## Late, or room to spare

A display shows a picture 60 times a second, and a program that is ready early waits for it. So the time between two frames is 16.7 ms on a fast device and on one that only just makes it. It can tell that a frame is late, but not that there is room. For that the lab also measures its own work in a frame, without the waiting.

These are the proposed limits:

| Limit | Proposed value |
| --- | --- |
| A late frame | Over 22 ms, so that a display of 50 frames a second is not late |
| Too many late | More than 1 in 5 |
| Room to spare | At most 1 in 20 late, and in 9 of 10 frames the work, scaled up to the higher number, fits in 80% of 16.7 ms |
| Clearly faster | At least 15% |

From four to eight riders at most doubles the work, so about 6.7 ms with four is enough. The work of the graphics card is not in it. If eight turn out too much for the card, their late frames show it.

The number never passes what [the park has room for](Skatepark-watch#how-many-riders). It also stops before the trees and houses would have to go, because those should not vanish while you watch.

## How a rider comes or goes

Riders outside the picture come and go first, and at once. A rider counts as outside when both the body and its shadow are more than 3 m from the edge. If everyone is in the picture, the lab waits 3 seconds and then fades one in or out in 0.6 seconds. The rider you follow never goes.

The strip and the mark number the riders who are there. So the one you follow can change from "8 of 8" to "4 of 4". The shirt stays the same.

## Together with DETAIL

The lab also [lowers DETAIL](Skatepark-look-speed#when-the-picture-is-slow) when the picture is slow. Extra riders must not cost you a sharp picture. So DETAIL is not judged while there are more than four riders, or while one is coming or going. When DETAIL changes, the riders are measured afresh.

## Invariants and contracts

- **`RidersByTime` decides the number** ([riders_by_time.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/riders_by_time.h)). It has no clock: you give it each frame's interval and work. Without a work time it never goes up. A frame that does not `count`, as in a pause or with the settings open, starts the measurement again.
- **`ShownRiders` decides who** ([shown_riders.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/shown_riders.h)). It changes what is drawn and can be clicked, never the ride.
- **`Riders` always holds the highest number the lab may reach.** It cannot add or remove one rider, because starts and bookings go by their index.
- **A capture keeps the number it opened with.**

## Known limits

- **Nothing was measured on a real display, graphics card, browser or phone.** The tests give the frame times themselves.
- **Hidden riders still ride.** They save drawing and no thinking, and a rider you see may wait for one you do not.
- **It can settle below 60 frames a second.** Eight riders stay while every frame takes 21 ms, and a faster display may drop towards 60.
- **The cast shadow of a fading rider goes or comes in one frame.**
- **The published page cannot turn it on,** because the [launcher](Launcher) does not take the option.

## Tests

`riders_by_time_tests.cpp` holds the limits and the memory with made-up frame times, `shown_riders_tests.cpp` holds who comes and goes, and `watch_riders_tests.cpp` does both through WATCH. The last one has mostly long tests.

```sh
ctest --preset dev -R '^kinetra_skatepark(_watch)?:'
```
