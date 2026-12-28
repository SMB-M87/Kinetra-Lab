# Evo's stored generations and worlds

You can keep creatures of Evo in two ways. A stored *generation* keeps who they were: their brains, to be put in a fresh meadow. A stored *world* keeps everything, so it goes on as if it had never stopped. Both are text files that read the same on every computer.

## Table of contents

- [Which one to use](#which-one-to-use)
- [Stored generations](#stored-generations)
- [Stored worlds](#stored-worlds)
- [What a world file leaves out](#what-a-world-file-leaves-out)
- [Versions](#versions)
- [Plants in a file](#plants-in-a-file)
- [The same on every computer](#the-same-on-every-computer)

[The command line](Evo-reference) · [Evo](Evo) · [Documentation index](Home)

## Which one to use

| | Generation | World |
| --- | --- | --- |
| Options | `--save`, `--load` | `--save-world`, `--load-world` |
| Holds | A line per creature: brain, body, tribe, role | Everything that lives, lies or stands in it |
| After loading | New places, new food, the energy of a newborn | Goes on tick for tick |
| Forgets | Know-how, handicap, a mind's state | The rules |
| Size | About 310 kB for a hundred creatures | The release's world of 114 creatures: 627 kB |

Use a generation to ask "what would these brains do in another place?" and a world to go on with a story. Both are written by a run without a window; the window and a film cannot store yet.

## Stored generations

The file has a line per creature: its number, parent, generation, tribe, role, what it ate, its children, energy and age, and its genome. When you load it, each brain comes back once and unmutated, grazers first and hunters after.

Know-how is not kept. A generation that had fire and huts has to discover them again, as founders do. A handicap is not kept either, so pass `--handicap` again.

There are four versions, and all are read:

- **3** holds ordinary bodies and temperaments.
- **4** adds the genes of bodies and temperaments that are not ordinary.
- **5** holds [minds](Evo-minds).
- **6** adds second parents and [preferences](Evo-family-and-bonds-parents#a-taste-for-others), for either kind of brain.

A file whose brains have another layout, that is, other senses or another number of units, is refused with the reason. That is deliberate: genes without the brain they belong to mean nothing.

## Stored worlds

A world file holds the creatures with their brains, places, traits and loads; the founders from which newcomers are drawn; food, patches and loose material; the camps and all that stands there; the chronicle and the counts; rocks, walls and the squares of open land seen so far; and the state of each random stream.

The last item is what makes the promise possible. A world restored from a file is, after any number of ticks, the same as the one that was never stored. A test holds it to that in every habitat. On the river even a trip in progress is kept, though not the path it took, and neither are finished trips.

What can be worked out again is not in the file: which surfaces to bump into follows from rocks and walls, and open land from its seed. The code is `World::store()` and `World::restored()` in [world_state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world_state.cpp).

## What a world file leaves out

The rules. How much food grows or what a hut costs comes from the program that reads the file. That is how the [world of the release](Evo-schools-and-duels-world) can live on under the rules of the next release.

Only what belongs to the world's own shape is in the file and wins over the program's settings: its habitat, its starting size, whether it settles and has tools, its patches, its ground and seasons, its carcasses and growth, its roads and stores, its [bonds](Evo-family-and-bonds), and how its creatures move and are fed. A [rule that was changed while it ran](Evo-rules) is in the file too, or the world would not go on as it was.

A duel, a loaded generation and a world of one founder live by special rules, which the file would lose. They cannot be stored as a world.

**In code nothing stops you.** Open a world that `World::store()` wrote from one founder with `regions_settings()` and the same start. Under default rules more food grows and it lives another life: a family of 32 became 184. Those settings also give carcasses to a world that had none.

## Versions

A world is written in the lowest version that can hold it. A world without anything new is therefore still written exactly as before, and old files stay comparable.

| Version | A world with |
| --- | --- |
| 2 | None of what follows |
| 3 | A fire lit by hand |
| 4 | Food scattered by hand |
| 5 | Bodies or temperaments that are not ordinary, or that drift |
| 6 | Minds, with the state of each |
| 7 | Bodies with momentum, with how fast each is turning |
| 8 | Plants under a star |
| 9 | Another use of the hand: wood, stone, a drought or hunters; or a [line that was sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own) |
| 10 | A [rule](Evo-rules) that differs from the world's own, or a system of the tick that is switched off |
| 11 | The [large world](Evo-habitats-regions), and no other |
| 12 | A [ground that wears, or seasons](Evo-ground), [carcasses or growth](Evo-carcasses-and-growth), or [roads or stores](Evo-roads-and-stores), in any habitat |
| 13 | [Bonds](Evo-family-and-bonds), with or without what version 12 has, in any habitat |

All twelve are read. Version 10 adds one line, `rules`, with only what differs: `food`, `mutation` and `hunters` with their values, and `off` with the name of each switched-off system. An unknown name, a value outside its range, or a system the world cannot run without is refused. Version 9 keeps the counts of the hand on a line with names, so a later tool adds a name and not a version; a name it does not know is refused. A line that was sent in stands there too, as `newcomer_4` for tribe 4, with the tick it came, the number of its first creature and its name. A mind's state is a list too, and one that is shorter reads with the rest at zero.

Version 11 is an exception to the lowest version: a large world without anything of versions 12 and 13 always has it, and no other world may. It adds the line `regions`, with the number of the layout and the place where the line started, and each event names a place. The places themselves are not in the file but in the program. A file with another layout number is therefore refused, or creatures would wake up inside walls that have moved. Which places were reached follows from the events; which ground was explored is not kept.

Version 12 adds the line `layers`. It names each layer the world has: `ground` and `roads` with their mode, and `seasons`, `carcasses`, `growth` and `stores` with `on`, each followed by all its numbers. Unlike other rules, these come from the file and not from the program, so this line is also the place to try other numbers. A number that is missing, unknown, or belongs to a layer the line does not name is refused.

With a ground the file also holds each changed cell, the ground's random stream, and for each piece of food whether it grew wild, came from the hand, or from a field or a store. With carcasses it holds each body that lies there, with the size it was seen at if that differs, and the line `layers` also has the sums of what the dead left and where it went. A file in which those do not add up is refused.

With roads it holds each worn square, who is wearing the ground and whom a road carries at that moment, and the distance walked with loads. With stores it holds where each one stands and each haul under way, with the camp it left and the camp it goes to.

Version 13 adds the line `bonds`: first whether a line `layers` follows (1 or 0), then the six numbers of the rule by name. Like those of the layers they come from the file. The block `acquaintances` has a line `knows` for each grazer that knows somebody or has just eaten: its number, whether it ate since the last round, how many it knows, and for each of those the number and the familiarity. A hunter or a relative among them is refused.

If children can have [two parents](Evo-family-and-bonds-parents), four things are added, still in version 13. The line `bonds` ends in `two_parents` and the size of the step in a preference. The block `second_parents` names the second parent of each creature that has one. The block `carried_generations` holds the generation along those who carried, where it differs from the creature's own. And the last `stream` is the one that births draw from. The genes of a creature with a taste are five longer.

An older world read with `--movement body` or `--brain-kind mind` is turned into one of those, starting at rest.

## Plants in a file

A world [under a star](Evo-bodies-and-ecology-plants) also holds its plant layer: the ledger with every count, the share of the fruit already used, and for each block of cells the plants, the litter, the soil and the fruit. Runs of equal cells are shortened to `value*count`.

Such a file is checked when it is read. If its cells, food and bodies do not hold what its ledger says, or an open world's blocks are not exactly its seen squares, it is refused. The release's open world grown under a star is about 1.6 MB after ten minutes, two thirds of it plants.

## The same on every computer

Fractions are written as the exact bits of the number, in hexadecimal, so nothing is rounded. A random stream needs more care, because C++ libraries keep and print the state of the same random generator differently, and the web build has another library than the Linux one. If a file held what a library prints, a world stored on one system would draw other numbers on the next.

So a `stream` line holds what the C++ standard describes: the last 624 words of the generator, oldest first, whichever library wrote them. Kinetra works those words out and builds the generator from them again ([random.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/random.h)); [random_state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/random_state.cpp) only writes and reads the text. A line with more or fewer than 624 numbers is refused.

To change what a file holds, see [Changing Evo](Evo-changing#a-new-member-of-the-world).
