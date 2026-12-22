# Evo's river between a tribe and its stone

On this map a river separates a tribe from the stone it needs. There are two places to wade across. The question it asks is whether a family can learn the way, and pass it on, instead of stumbling across by chance each time.

## Table of contents

- [The map](#the-map)
- [Learning the way across](#learning-the-way-across)
- [Measuring a trip](#measuring-a-trip)
- [What always holds](#what-always-holds)

[Habitats](Evo-habitats) · [Evo](Evo) · [Documentation index](Home)

## The map

This is the small river map. The river of the [large world](Evo-habitats-regions) has the same fords and the same field of stone, but no end.

The river runs from top to bottom through the right half of the meadow and is 3 units wide. To a creature it is a wall with two gaps, sensed like any wall. The gaps are the *fords*: the narrow one above lets two bodies through side by side, the wide one below five.

Wood grows only on the near bank, where the family starts and where all camps stand. Stone grows only on the far bank, in a field in line with the narrow ford. The three stones for the first hearth lie beside the founder, so fire needs no crossing. A hut does, and so does everything after it that takes stone.

You start this map with `--habitat river` in the lab's own program; add `--graduates --settle --one-founder` for a single family. The launcher's RIVER card starts the large world beside its river.

## Learning the way across

At first a grazer crosses by accident. If it then finds a stone and brings it home, the tribe has learned something. The creature now knows the ford, the camp remembers which ford its fastest trip used, and other grazers of the tribe learn it at that camp's fire, exactly as they learn [the crafts](Evo-settling#how-know-how-travels).

The game calls this ACROSS. A grazer that knows it, and whose camp wants stone, no longer wanders: it walks to its camp's ford and on to the stone field. It sets out once it is well fed, a little before it could have a child, and turns back for food when it gets [too hungry on the way](Evo-decisions-settling#learning-the-way-across).

ACROSS is also a sixth step on the ladder at the top of the screen, wherever a river lies. The step means that a line brought stone across, not that anyone learned it. It therefore still appears with `--no-across`, the option that switches the learning off so that it can be compared.

It helps: once a camp knows a ford, its line walks straighter to the stone than a line that cannot learn the way. A later generation does not walk straighter than an earlier one, because ACROSS spreads through a tribe within a generation or two. The [findings](Evo-findings-river) have the numbers.

## Measuring a trip

A trip starts when a grazer is born or leaves its camp with empty hands, and ends when it picks up its first stone on the far bank. The world records how far it walked and how long the shortest possible walk through either ford was. The two together say how direct it was. It also records when the ford became the grazer's goal, and how often it gave that up for food or other work. With `--observe` every finished trip is written to a file ([observed runs](Evo-reference-observed#one-line-per-trip)).

## What always holds

- **Only a world with a river uses it** (`has_river()`). This map comes from `river_of()` in [river.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/river.h), and a meadow too small for two fords and a far bank is refused.
- **The shortest walk is never shorter than the straight line**, and is the same in both directions (`River::shortest()`).
- **A stored river world goes on exactly**, even while a grazer is on its way back with a stone. Finished trips are not stored.
- **The river has no school of its own.** The list of habitats with a school (`habitats`) holds four; `all_habitats` holds all six.

The rules of trips and fords are in [wayfaring.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/wayfaring.cpp).
