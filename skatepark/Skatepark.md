# Skatepark: a park of ramps, rails and stairs

Skatepark is a lab in which you ride a skateboard in 3D through a park of ramps, rails, stairs and ledges. [Riding the skatepark](Skatepark-riding) tells how to ride. This page is about the park itself: how it is described, when a park is refused, how it becomes something to ride on, and how to add a kind of part.

## Table of contents

- [Looking at the park](#looking-at-the-park)
- [A park is a list of parts](#a-park-is-a-list-of-parts)
- [Where a part stands](#where-a-part-stands)
- [What may stand where](#what-may-stand-where)
- [Parts made of pieces](#parts-made-of-pieces)
- [From parts to solids](#from-parts-to-solids)
- [Grass](#grass)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Labs](Labs) · [Documentation index](Home)

Subpages: [Riding the skatepark](Skatepark-riding) · [Tricks and grinding](Skatepark-tricks) · [The rider's body](Skatepark-rider) · [Other riders](Skatepark-riders) · [Watching them](Skatepark-watch) · [Look and sound](Skatepark-look) · [The BUILD screen](Skatepark-build) · [The rules of building](Skatepark-building) · [Keeping your parks](Skatepark-parks) · [The park file](Skatepark-park-file)

## Looking at the park

Skatepark has one card in the [launcher](Launcher), THE PARK, and a program of its own:

```sh
cmake --build --preset graphics --target kinetra_skatepark
build-graphics/kinetra_skatepark
```

You see the park from behind the board. C shows it as a map, B lets you [change it](Skatepark-build), and V shows [others riding it](Skatepark-watch). The program takes a few options:

- `--watch` starts with those others, and `--riders 8` puts them [in your own ride](Skatepark-riders#seeing-them).
- `--parts` opens no window: it prints every part with its place and sizes, and ends.

## A park is a list of parts

Drawing the park, bumping into it and building one yourself all need to know what stands where. If each kept its own list, a rail could be drawn in one place and felt in another. So there is one description, and everything else is worked out from it.

```mermaid
flowchart LR
    Park["Park: a list of parts"] --> Check["park_problems:<br/>is this park possible?"]
    Park --> Model["ParkModel:<br/>the park in 3D"]
    Park --> View["draw_from_above:<br/>the map"]
    Park --> Solids["park_scene:<br/>what the wheels touch"]
    Park --> Print["--parts: the list as text"]
```

*Takeaway:* the check, both pictures, the ground under the wheels and the printed list all read the same parts.

A `Part` has a kind, a surface such as concrete or metal, a place, a turn and sizes. There is one kind for each thing a builder would pick: a bank, a quarter, a funbox, a round rail. What belongs to a thing, such as the deck behind a quarter, is one of its sizes and no part of its own.

Sizes have names. A bank has a length, a width, a height and a deck; a flight of stairs also has a number of steps. For each kind, `size_limits` gives the sizes it has with the smallest and largest value. The types are in [parts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/parts.h).

`reference_park()` is the park that comes with the lab: 30 parts, from the grass to the speed bump.

## Where a part stands

Lengths are in metres. In the park, x points right, y points north and z points up. `place` is the middle of the part and `base` the height of the floor it stands on.

A part also has axes of its own, and **its own x axis points down its slope**. A bank or a quarter therefore has its deck at the other, high end. `turn` counts steps of 45° counterclockwise from the park's x axis, from 0 to 7. A bank with turn 6 slopes down toward the south.

`extent` gives the box around a part in its own axes, and `in_park` turns a point in those axes into a point in the park.

## What may stand where

A rail on a platform is fine. A rail that floats beside it, or a ledge halfway inside a ramp, is a mistake. `park_problems` finds such mistakes and gives a sentence for each, such as "ledge and bank take the same place" or "square rail stands on nothing". An empty list means that the park is good.

It first checks each part by itself. Only when all sizes are right does it compare the parts with each other:

- **Ground and grass** always lie at height 0, and any other part may stand on them or be sunk into them. Two pieces of ground may not overlap, and one that lies [wholly under the grass](Skatepark-building#parts-and-the-grass) is refused. What stands higher is a platform.
- **A raised part** needs a platform or a pad under all of it, with the top at its `base`. It may stand across several that touch: the engine's [`covered`](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-shapes#covered-by-several-shapes) tells whether they carry it together.
- **A down rail or a down ledge** may run along a bank or stairs when it follows the slope exactly: the same direction, start, length and `drop`. Its `base` is the floor it starts from. Its lower end may not hang in the air.
- **Everything else** may touch, but not take the same place.

Heights and overlaps within 1 cm, `touching`, count as equal. A park holds at most 200 parts, `most_parts`. When all of that is right, `park_problems` tries to build each part, because sizes that are allowed one by one can still give no shape.

[The rules of building](Skatepark-building) lists the reasons a player can meet.

## Parts made of pieces

A funbox is a ramp with a ledge behind it and a low bench behind that. The bench is shorter than the ramp is wide, so there is free ground beside it. One box around the whole would claim that ground.

`pieces` therefore gives the boxes a part really consists of, each with its own bottom and top. A piece with a size of 0 is not there. A down rail or a down ledge has a sloping run and, when its length is above 0, a flat piece before it. `places` gives the same boxes turned and placed in the park, and the overlap check compares those. The top of a part is the top of its highest piece.

## From parts to solids

A wheel cannot roll on a list of sizes. [pieces.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/pieces.cpp) therefore builds each part from the [solids](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-solid-scene) of the engine: a bank becomes a block, a quarter a curve with a metal tube along its edge, the bowl a basin, the grass a field of heights. `solids` gives those of one part, each with its surface. `park_scene` puts all of them in one scene and remembers which belong to which part.

The scene does not end at the edge of the park. `land_around` continues the grass for 600 m on every side, and the trunks and houses [around the park](Skatepark-look#around-the-park) are solid as well.

Two blocks that only touch leave a hairline between them, through which something could fall. A ground part is therefore 3 cm wider on each side at its foot than at its top, so that neighbors overlap below the surface.

## Grass

Grass is not flat, so its part, `terrain`, has a grid of heights in place of sizes. The lines of that grid may lie at any distance from each other. In the reference park some are 18 cm apart, along the edge of the concrete, and others more than 30 m.

Under concrete and asphalt the grass lies 15 cm lower. Two surfaces at exactly the same height would flicker through each other in a picture with depth.

## Invariants and contracts

- **Check before you use.** `extent`, `pieces`, `places` and `top` expect a part without a `size_problem`. A park from outside goes through `park_problems` first.
- **A size a kind does not have must be 0.** Any other value is refused, so a mistyped size does not pass in silence. The same goes for a height grid on anything but terrain.
- **Size problems come alone.** While a part has one, `park_problems` does not report what overlaps or floats.
- **The first pieces have a fixed order:** ramp, ledge, bench for a funbox, and run before flat piece for what goes down.
- **The park knows no window and no file.** It is the library `kinetra_skatepark_logic`; both views are in `kinetra_skatepark_presentation`, and [the park file](Skatepark-park-file) is `kinetra_skatepark_saves` ([layers of a lab](Shared-architecture-targets#the-layers-of-one-lab)).

## Common changes

**Change the reference park.** Edit [reference_park.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/reference_park.cpp) and run the tests: they fail on a part that floats or overlaps, and on a changed number of parts of a kind.

**Add a kind of part.** Add it to `PartKind` with its name and its limits in [parts.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/parts.cpp). Give it an `extent` when that is more than length by width, and `pieces` when one box is not enough. Build its solids in `pieces.cpp`; the picture in 3D is made from those, so it needs nothing more. Then draw it on the map in [top_view.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/top_view.cpp), and write its [explain card](Shared-cards) `skatepark.park.<name>`. A [mural](Skatepark-look#murals-and-wear) is up to you.

## Tests

The tests try every limit of every kind on both sides, small parks with parts that touch, float or run down, and the reference park as a whole. Lines straight down, 5 cm apart, look for holes in it. Others compare what is drawn in 3D with the solids, and read pixels back from the picture.

```sh
ctest --preset dev -R '^kinetra_skatepark'
ctest --preset graphics -R 'skatepark'
```
