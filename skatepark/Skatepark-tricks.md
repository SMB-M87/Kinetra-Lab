# Tricks and grinding on the skateboard

A jump becomes a trick when you turn the board under your feet, grab it, or come down on a rail and slide along it. This page tells how to do each of them, when a trick counts and when it throws you off, and how the work is divided in the code. It is for whoever wants to land one, and for whoever wants to add one.

## Table of contents

- [Doing a trick](#doing-a-trick)
- [Landing it](#landing-it)
- [Grinding](#grinding)
- [What you are told](#what-you-are-told)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Known limits](#known-limits)
- [Tests](#tests)

[Riding the skatepark](Skatepark-riding) · [Skatepark](Skatepark) · [Documentation index](Home)

## Doing a trick

Pop, and in the air hold TRICK (F, B on a controller, or the button on the screen) together with a direction:

| Direction | Trick | The board |
| --- | --- | --- |
| Left | Kickflip | Turns once around its length |
| Right | Heelflip | The same, the other way |
| Down | Shove-it | Turns half around, flat |
| Up | Grab | Stays; a hand holds it until you let go |

You may hold TRICK before the jump already. The direction then does not steer while you pop, because one stick serves both. During a flip it does not turn you either; during a grab it does.

One press gives one trick, and one jump holds one. Otherwise holding the button would start a flip on every small hop.

## Landing it

A flip or a shove-it takes 0.4 seconds. What happens when the ground comes sooner depends on how far it was:

```mermaid
flowchart LR
    Down["The wheels touch"] --> Far{"How far was<br/>the flip?"}
    Far -->|"at most 25%"| Dropped["Nothing happened:<br/>you roll on"]
    Far -->|"in between"| Fall["You fall"]
    Far -->|"75% or more"| Caught["Caught"]
    Caught --> Wheels["Four wheels down,<br/>or on an edge: it counts"]
```

*Takeaway:* a flip that has only just begun is forgiven and one that is nearly done is caught; only the middle throws you off.

The last quarter is a gift of `help`, the value that also [keeps your balance](Skatepark-riding#who-does-what). Without help only a whole turn lands. A grab never makes you fall, but counts only when you held it for at least 0.2 seconds.

A trick gets its name when all four wheels are down or the board locks onto an edge. One that ends in a tumble does not count. Done while rolling backwards, it is called *fakie*, as in "fakie kickflip".

## Grinding

There is no button for it. Come down close to a rail, a ledge or a coping, with the board nearly along it and faster than 1 m/s, and the board slides along the edge by itself. It catches only on the way down.

A grind ends in one of three ways:

- **You pop.** Hold left or right with it and you leave on that side.
- **The edge ends.** The rider then stands up a little, which keeps a slow grind from ending in a fall.
- **You get too slow.** Under 0.4 m/s the board lets go.

After losing an edge the board waits 0.1 seconds before it can catch one again. Being off for up to 0.15 seconds still counts as the same grind; after more, the next catch is a new one with a name of its own. A grind is named, "50-50 grind", when it lasted at least 0.15 seconds and you ride away from it, or go on to the next edge.

## What you are told

The strip on the screen shows the last trick that counted, with a dot that is lit for two seconds of riding. When a grind and the flip off its end land together, it names both: "50-50 grind + kickflip". While you slide, the strip says that you are grinding. [What you hear](Skatepark-look#sound) follows the same moments.

## How it works

The physics knows one body: rider and board together. It never flips. `TrickState` in [tricks.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/tricks.h) counts how far the trick is, and only the drawn board turns. The camera and the rider stay level.

The drawn board is whole after 0.3 seconds, not 0.4. That is the earliest moment at which a trick can be caught, and a board that lands early would otherwise jump to its end. `BoardTurn` also measures how much room is left under the wheels. When the ground comes before the turn is done, it presses the board flat, so that the board never goes through the ground.

A grind is a slide of the engine: the lab only says when the board [may catch an edge](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body#in-the-air-and-along-an-edge).

`Rider::step` returns `RideEvents`: what happened in that one step, such as a pop, a landing and its speed, a grind that began or a trick that counted. Sound and the strip need the moment; a stored ride does not, so the events are no part of the state.

## Invariants and contracts

- **Collect the events of every step.** A frame can take several steps, and an event is told once.
- **A restart ends a grind without an event.** Whatever lasts as long as a grind follows `Rider::grinding()`.
- **Count with `tricks.landed`, not with `tricks.last`.** The same trick twice changes only the first. A grind and a flip that land in one step add two: `last` is then the flip, and `grind_landed` in the events holds the grind.
- **A board may touch nothing with its wheels and still not be in the air:** while it grinds, and while it lies on an edge with its underside. Neither counts time in the air, and no trick starts there.
- **`airborne()` is already true for a tick while the rider crouches,** because the wheels lose their load. Whoever waits for a jump also looks at the height.
- **A ride without tricks keeps its fingerprint.** The trick state counts only once there is one.

## Common changes

**Change how forgiving a trick is.** All values are in one block of [feel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/feel.h): `flip_seconds`, `trick_begun` and `catch_help` for tricks, the names with `grind_` for grinding.

**Add a trick.** Add it to `Trick`, before `grind`, because everything before that is done in the air. In [tricks.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/tricks.cpp) give it a name, a direction in `asked_trick` and a turn in `board_turn`. What the body does is decided by [`moves_of`](Skatepark-rider#from-a-ride-to-a-body).

## Known limits

- A board can grind along an edge, never across it.
- A slow grind off the end of a ledge still ends in a fall now and then.
- The [soft spot](Skatepark-look#light-and-shadow) that replaces the shadow under the board does not turn along in a shove-it.

## Tests

`trick_tests.cpp` lands every trick forward and backwards, early, halfway and nearly done, and grinds each kind of edge. `board_turn_tests.cpp` holds the drawn board clear of the feet and the ground, and `ride_sound_tests.cpp` the strip and the sounds.

```sh
ctest --preset dev -R '^kinetra_skatepark(_play)?:'
```
