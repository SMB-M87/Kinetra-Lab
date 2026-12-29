# Where Evo's open world comes from

The launcher's card OPEN WORLD does not found a new world. It opens one that already has a past: ten simulated minutes in which four tribes spread, met and built their first camps. This page tells where that world comes from, how a creature of your own can join it, and how it lives on from one release to the next.

## Table of contents

- [Four tribes, one world](#four-tribes-one-world)
- [Stored once, opened by everyone](#stored-once-opened-by-everyone)
- [Send a creature of your own](#send-a-creature-of-your-own)
- [On to the next release](#on-to-the-next-release)
- [The hunter beside the world](#the-hunter-beside-the-world)

[Schools and duels](Evo-schools-and-duels) · [Evo](Evo) · [Documentation index](Home)

## Four tribes, one world

The founders are the graduates of the four [habitat schools](Evo-schools-and-duels#habitat-schools): eight each from the meadow, the maze, the rift and the open world. Each school is a tribe with a color: orange, sky blue, green and yellow. The world starts with 48 creatures, twelve of each. It is the open habitat with [settling](Evo-settling), on seed 4. It was chosen because the four tribes lived together longest on it; with the schools of today that is no longer so.

You can found the same world from its beginning with `--graduates --habitat open --settle --seed 4`.

The tribes do not stay together. On most seeds one of them holds the whole world within half an hour, and on six or seven of eight seeds that is the rift's ([which tribe lasts](Evo-findings-tribes)). What would let several kinds live side by side is an open question.

## Stored once, opened by everyone

The world as it stood after ten minutes is a text file, [open.world](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.world), compiled into the program. It holds 114 creatures in 50 camps. The rift's tribe has 84 of them, the meadow's 13, the maze's 11 and the open world's 6. They are in generation 15 on average. Some have found fire; nobody has built a hut yet.

The launcher's card OPEN WORLD opens it, and so does `--open-world` in the lab's own program. The launcher's [untouched menu](Launcher#when-nobody-is-there) plays it too. RESTART in the debug menu goes back to this same moment.

The file holds the world but not its rules. Those are the rules of the program that reads it. That is on purpose: a world from one release can go on living under the rules of the next.

## Send a creature of your own

Say a creature did well in a meadow of yours. Can its family also hold out among four tribes that were there first? In the window you [press SEND or let in a file](Evo-playing-newcomer). On the command line you keep its [code](Evo-schools-and-duels#codes-duels-and-tournaments) in a file with a name before it:

```sh
echo "Yara $(kinetra_evo --seed 1 --seconds 900 --code | tail -1)" > yara.evo
kinetra_evo --open-world --send yara.evo --seconds 1800
```

Eight exact copies walk in as a new tribe, and from then on they live, breed and change like everyone else. The [census](Evo-reference#the-census) gives the line a column of its own, and the run ends by telling how it fared:

```text
Yara's line: 105 live after 30 min 0 s (tribe 4; in this run most 121, generation 43): it lasted
```

A line has *lasted* when some of it still live thirty simulated minutes after it walked in. If it dies out, the report says after how long. The highest number and the generation count from the start of this run, because a stored world keeps only when a line came, who was its first creature and what it is called.

The eight arrive scattered over the land where the world began, outside every camp. A group that arrives together shares one spot and its food, and in trials it died out within five minutes more often.

**The file** holds at most 4,096 bytes. A name has up to 24 letters, digits, spaces and hyphens; other characters are left out. A code without a name is called Newcomer, with the last four characters of the code.

**Who may come in.** Only a grazer, because the report follows families and a hunter's line cannot be followed. A mind needs a world of [minds](Evo-minds). A world takes four such lines in its whole life, also when an earlier one has died out, and needs room for eight more creatures. A world that tells the story of one line, such as the [large world](Evo-habitats-regions), refuses a second: its feed, camera and closing card would take the strangers for the family. A refusal gives its reason and leaves the world as it was.

You can send a line into any other stored world with `--load-world`, store the result with `--save-world`, and send the next one into that. With a window instead of `--seconds`, you [follow the line](Evo-playing-newcomer#following-the-line) by its name.

## On to the next release

A maintainer has two ways to prepare the world for a new release:

- **Carry it on.** The build target `kinetra_evo_advance_open_world` runs the stored world for ten more minutes under the new rules. Then every school with fewer than eight living grazers sends graduates until it has eight, so no tribe is missing from the new release. Creatures, camps and land stay. If the population limit leaves no room for all of them, it stops without saving.
- **Begin again.** `kinetra_evo_found_open_world` founds a new world from the graduates. You need this when the old file can no longer be read. A test fails in that case, so a release cannot lose its world unnoticed.

```sh
cmake --build --preset release --target kinetra_evo_advance_open_world
```

## The hunter beside the world

In [LAB](Evo-hand#five-more-in-lab) your hand can release hunters. Each is a copy of a hunter that has been to school, and the open world holds none and holds no school at its start. Neither does the large world behind the launcher's cards. So one hunter is stored for both, as a creature code in [open.hunter](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.hunter): Demo's pupil for the world's seed. The packs that come at [night](Evo-habitats-night#night-and-day) in other worlds are copies of it too.

It belongs to your hand, not to the world, so no new hunter walks in after the last one dies. When Demo's school changes, `kinetra_evo_hold_open_hunter` stores it again.
