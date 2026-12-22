# Where Evo's open world comes from

When you leave the launcher's menu alone, Evo does not show a new world. It opens one that already has a past: ten simulated minutes in which four tribes spread, met and built their first camps. This page tells where that world comes from and how it lives on from one release to the next.

## Table of contents

- [Four tribes, one world](#four-tribes-one-world)
- [Stored once, opened by everyone](#stored-once-opened-by-everyone)
- [On to the next release](#on-to-the-next-release)
- [The hunter beside the world](#the-hunter-beside-the-world)

[Schools and duels](Evo-schools-and-duels) · [Evo](Evo) · [Documentation index](Home)

## Four tribes, one world

The founders are the graduates of the four [habitat schools](Evo-schools-and-duels#habitat-schools): eight each from the meadow, the maze, the rift and the open world. Each school is a tribe with a color: orange, sky blue, green and yellow. The world starts with 48 creatures, twelve of each. It is the open habitat with [settling](Evo-settling), on seed 4, a seed on which the four tribes live together for longest.

You can found the same world from its beginning with `--graduates --habitat open --settle --seed 4`.

The tribes do not stay together. On most seeds one of them holds the whole world within half an hour, and which one depends on the seed, because their graduates are about equally good. What would let several kinds live side by side is an open question ([findings](Evo-findings)).

## Stored once, opened by everyone

The world as it stood after ten minutes is a text file, [open.world](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.world), compiled into the program. It holds 114 creatures in 50 camps. The rift's tribe has 84 of them, the meadow's 13, the maze's 11 and the open world's 6. They are in generation 15 on average. Some have found fire; nobody has built a hut yet.

`--open-world` in the lab's own program opens it. No card of the launcher does, but its [untouched menu](Launcher#when-nobody-is-there) plays it. RESTART in the debug menu goes back to this same moment.

The file holds the world but not its rules. Those are the rules of the program that reads it. That is on purpose: a world from one release can go on living under the rules of the next.

## On to the next release

A maintainer has two ways to prepare the world for a new release:

- **Carry it on.** The build target `kinetra_evo_advance_open_world` runs the stored world for ten more minutes under the new rules. Then every school with fewer than eight living grazers sends graduates until it has eight, so no tribe is missing from the new release. Creatures, camps and land stay. If the population limit leaves no room for all of them, it stops without saving.
- **Begin again.** `kinetra_evo_found_open_world` founds a new world from the graduates. You need this when the old file can no longer be read. A test fails in that case, so a release cannot lose its world unnoticed.

```sh
cmake --build --preset release --target kinetra_evo_advance_open_world
```

## The hunter beside the world

In [LAB](Evo-hand#three-more-in-lab) your hand can release hunters. Each is a copy of a hunter that has been to school, and the open world holds none and holds no school at its start. Neither does the large world behind the launcher's cards. So one hunter is stored for both, as a creature code in [open.hunter](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.hunter): Demo's pupil for the world's seed. The packs that come at [night](Evo-habitats-night#night-and-day) in other worlds are copies of it too.

It belongs to your hand, not to the world, so no new hunter walks in after the last one dies. When Demo's school changes, `kinetra_evo_hold_open_hunter` stores it again.
