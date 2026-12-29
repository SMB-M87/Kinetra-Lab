# What each version of Evo's world files holds

Evo has learned many things since its first stored world, and each needs a place in the file. So a world file starts with a version. This page tells which version a world gets, what each one adds, and when a file is refused. Read it when you compare two files, edit one by hand, or add something that a world has to remember.

## Table of contents

- [Which version a world gets](#which-version-a-world-gets)
- [The hand, rules and minds](#the-hand-rules-and-minds)
- [The large world](#the-large-world)
- [Ground, carcasses, roads and stores](#ground-carcasses-roads-and-stores)
- [Bonds, parents and acts](#bonds-parents-and-acts)

[Stored generations and worlds](Evo-reference-files) · [Evo](Evo) · [Documentation index](Home)

## Which version a world gets

A world is written in [the lowest version](Evo-reference-files#versions) that can hold it:

| Version | A world with |
| --- | --- |
| 2 | None of what follows |
| 3 | A fire lit by hand |
| 4 | Food scattered by hand |
| 5 | Bodies or temperaments that are not ordinary, or that drift |
| 6 | Minds, with the state of each |
| 7 | Bodies with momentum, with how fast each is turning |
| 8 | Plants under a star |
| 9 | Another use of the hand: wood, stone, a flood, a drought, hunters or a move; or a [line that was sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own) |
| 10 | A [rule](Evo-rules) that differs from the world's own, or a system of the tick that is switched off |
| 11 | The [large world](Evo-habitats-regions), and no other |
| 12 | A [ground that wears, or seasons](Evo-ground), [carcasses or growth](Evo-carcasses-and-growth), or [roads or stores](Evo-roads-and-stores), in any habitat |
| 13 | [Bonds](Evo-family-and-bonds), with or without children of two parents, [acts](Evo-family-and-bonds-acts) and what version 12 has, in any habitat |

All twelve are read. An older world read with `--movement body` or `--brain-kind mind` is turned into one of those, starting at rest.

## The hand, rules and minds

Version 9 keeps the counts of the hand on a line with names, so a later tool adds a name and not a version; a name it does not know is refused. A running drought stands there as `drought_ticks` with the ticks it has left, and a running [flood](Evo-hand-flood) as `flood_ticks` with its ticks and its place. A line that was sent in stands there too, as `newcomer_4` for tribe 4, with the tick it came, the number of its first creature and its name.

Version 10 adds one line, `rules`, with only what differs: `food`, `mutation` and `hunters` with their values, and `off` with the name of each switched-off system. An unknown name, a value outside its range, or a system the world cannot run without is refused.

A mind's state is a list too, and one that is shorter reads with the rest at zero.

## The large world

Version 11 is an exception to the lowest version: a large world without anything of versions 12 and 13 always has it, and no other world may. It adds the line `regions`, with the number of the layout and the place where the line started, and each event names a place. The places themselves are not in the file but in the program. A file with another layout number is therefore refused, or creatures would wake up inside walls that have moved. Which places were reached follows from the events; which ground was explored is not kept.

## Ground, carcasses, roads and stores

Version 12 adds the line `layers`. It names each layer the world has: `ground` and `roads` with their mode, and `seasons`, `carcasses`, `growth` and `stores` with `on`, each followed by all its numbers. Unlike other rules, these come from the file and not from the program, so this line is also the place to try other numbers. A number that is missing, unknown, or belongs to a layer the line does not name is refused.

With a ground the file also holds each changed cell, the ground's random stream, and for each piece of food whether it grew wild, came from the hand, or from a field or a store. With carcasses it holds each body that lies there, with the size it was seen at if that differs, and the line `layers` also has the sums of what the dead left and where it went. A file in which those do not add up is refused.

With roads it holds each worn square, who is wearing the ground and whom a road carries at that moment, and the distance walked with loads. With stores it holds where each one stands and each haul under way, with the camp it left and the camp it goes to.

## Bonds, parents and acts

Version 13 adds the line `bonds`: first whether a line `layers` follows (1 or 0), then the six numbers of the rule by name. Like those of the layers they come from the file. The block `acquaintances` has a line `knows` for each grazer that knows somebody or has just eaten: its number, whether it ate since the last round, how many it knows, and for each of those the number and the familiarity. A hunter or a relative among them is refused.

If children can have [two parents](Evo-family-and-bonds-parents), four things are added, still in version 13. The line `bonds` goes on with `two_parents` and the size of the step in a preference. The block `second_parents` names the second parent of each creature that has one. The block `carried_generations` holds the generation along those who carried, where it differs from the creature's own; a child that is not one below its living carrier, or not level with the others of that carrier, is refused. And the last `stream` is the one that births draw from. The genes of a creature with a taste are five longer.

If creatures [look after each other](Evo-family-and-bonds-acts), the line `bonds` ends in `acts` and their names, always in the order `near,share,call`. Where they share food, a line `gifts` follows the blocks about parents. It holds the number of gifts and their energy, first to family and then to friends. Unknown acts, the same ones in another order, or gifts without energy are refused.
