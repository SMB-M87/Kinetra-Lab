# Skatepark: a park of ramps, rails and stairs

Skatepark is the start of a lab in which you will ride a skateboard. So far it holds the park itself: a list of ramps, rails, stairs and ledges, and a window that shows them from above. There is nothing to ride yet. This page explains how a park is described, when a park is refused, and how to add a kind of part.

## Table of contents

- [Looking at the park](#looking-at-the-park)
- [A park is a list of parts](#a-park-is-a-list-of-parts)
- [Where a part stands](#where-a-part-stands)
- [What may stand where](#what-may-stand-where)
- [Parts made of pieces](#parts-made-of-pieces)
- [Grass](#grass)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Labs](Labs) · [Documentation index](Home)

## Looking at the park

The lab is not in the launcher. Build and start its own program:

```sh
cmake --build --preset graphics --target kinetra_skatepark
build-graphics/kinetra_skatepark
```

The whole park fills the window. The wheel zooms, and W A S D or the arrows move the view. With `--parts` the program opens no window: it prints every part with its place and sizes, and ends.

## A park is a list of parts

Drawing the park, bumping into it and building one yourself all need to know what stands where. If each kept its own list, a rail could be drawn in one place and felt in another. So there is one description, and everything else is worked out from it.

```mermaid
flowchart LR
    Park["Park: a list of parts"] --> Check["park_problems:<br/>is this park possible?"]
    Park --> View["draw_from_above:<br/>the view in the window"]
    Park --> Print["--parts: the list as text"]
```

*Takeaway:* the check, the picture and the printed list all read the same parts.

A `Part` has a kind, a surface such as concrete or metal, a place, a turn and sizes. There is one kind for each thing a builder would pick: a bank, a quarter, a funbox, a round rail. What belongs to a thing, such as the deck behind a quarter, is one of its sizes and no part of its own.

Sizes have names. A bank has a length, a width, a height and a deck; a flight of stairs also has a number of steps. For each kind, `size_limits` gives the sizes it has with the smallest and largest value. That one table serves the check and the printed list. The types are in [parts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/parts.h).

`reference_park()` is the park you see: 30 parts, from the grass to the speed bump.

## Where a part stands

Lengths are in metres. In the park, x points right, y points north and z points up. `place` is the middle of the part and `base` the height of the floor it stands on.

A part also has axes of its own, and **its own x axis points down its slope**. A bank or a quarter therefore has its deck at the other, high end. `turn` counts steps of 45° counterclockwise from the park's x axis, from 0 to 7. A bank with turn 6 slopes down toward the south.

`extent` gives the box around a part in its own axes, and `in_park` turns a point in those axes into a point in the park.

## What may stand where

A rail on a platform is fine. A rail that floats beside it, or a ledge halfway inside a ramp, is a mistake. `park_problems` finds such mistakes and gives a sentence for each, such as "ledge and bank take the same place" or "square rail stands on nothing". An empty list means that the park is good.

It first checks each part by itself. Only when all sizes are right does it compare the parts with each other:

- **Ground and grass** always lie at height 0, and any other part may stand on them or be sunk into them. Two pieces of ground may not overlap. What stands higher is a platform.
- **A raised part** needs something under it: a platform or a pad whose top is at its `base`.
- **A down rail or a down ledge** may run along a bank or stairs, when both go down equally far in the same direction. Its `base` is the floor it starts from, and it ends `drop` lower.
- **Everything else** may touch, but not take the same place.

Heights and overlaps within 1 cm, `touching`, count as equal.

Some odd parks still pass. A part may hang partly over the edge of its platform, and a down rail may be longer than its bank or stand beside the middle of it.

## Parts made of pieces

A funbox is a ramp with a ledge behind it and a low bench behind that. The bench is shorter than the ramp is wide, so there is free ground beside it. One box around the whole would claim that ground.

`pieces` therefore gives the boxes a part really consists of, each with its own bottom and top. A piece with a size of 0 is not there. A down rail or a down ledge has a sloping run and, when its length is above 0, a flat piece before it. Most other parts are one piece. `places` gives the same boxes turned and placed in the park, and the overlap check compares those. The top of a part is the top of its highest piece.

## Grass

Grass is not flat, so its part, `terrain`, has a grid of heights in place of sizes. The lines of that grid may lie at any distance from each other. In the reference park some are 18 cm apart, along the edge of the concrete, and others more than 30 m. Even steps would either blur that edge or need far more heights.

Under concrete and asphalt the grass lies 15 cm lower. Two surfaces at exactly the same height would flicker through each other in a picture with depth.

## Invariants and contracts

- **Check before you use.** `extent`, `pieces`, `places` and `top` expect a part without a `size_problem`. A park from outside goes through `park_problems` first.
- **A size a kind does not have must be 0.** Any other value is refused, so a mistyped size does not pass in silence. The same goes for a height grid on anything but terrain.
- **Size problems come alone.** While a part has one, `park_problems` does not report what overlaps or floats.
- **The first pieces have a fixed order:** ramp, ledge, bench for a funbox, and run before flat piece for what goes down.
- **The park knows no window and no file.** It is the library `kinetra_skatepark_logic`; the view is `kinetra_skatepark_presentation` ([layers of a lab](Shared-architecture-targets#the-layers-of-one-lab)).

## Common changes

**Change the reference park.** Edit [reference_park.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/reference_park.cpp) and run the tests: they fail on a part that floats or overlaps, and on a changed number of parts of a kind.

**Add a kind of part.** Add it to `PartKind` with its name and its limits in [parts.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/parts.cpp). Give it an `extent` when that is more than length by width, and `pieces` when one box is not enough. Then draw it in [top_view.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/top_view.cpp).

## Tests

The tests try every limit of every kind on both sides, small parks with parts that touch, float or run down, and the reference park as a whole. Those of the view read pixels back from the picture.

```sh
ctest --preset dev -R '^kinetra_skatepark'
ctest --preset graphics -R 'skatepark'
```
