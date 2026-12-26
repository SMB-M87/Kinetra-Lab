# Why Evo's ground and seasons work this way

A place that wears out should give a family a reason to move on, and a year should give it a reason to be elsewhere later. Both ideas touch the oldest rule of Evo, that food falls evenly, so each had to be added without spoiling what was measured before. This page tells which choices were made for that, and why the result is an option and not the normal world.

## Table of contents

- [Why both are off](#why-both-are-off)
- [A ground you can measure](#a-ground-you-can-measure)
- [What counts as use](#what-counts-as-use)
- [Places that differ](#places-that-differ)
- [Seasons move food and add none](#seasons-move-food-and-add-none)

[Evo's world and bodies](Evo-decisions-world) · [Evo: decisions](Evo-decisions) · [Documentation index](Home)

What the two do is on the page about the [ground and the seasons](Evo-ground).

## Why both are off

A bar was written down before the first run: from each of the four starts, at most one family in eight more may die out than in the control, and at most one fewer may reach its goal. No setting met it on both sets of eight seeds. On worn ground more families died, and it was not shown that they move ([findings](Evo-findings#worn-ground-and-seasons)).

A creature smells food and not soil, so it cannot know that the next field is better. What spared the families also kept the ground so good that there was nothing to notice. Other numbers do not solve that; first a family needs something it can do about poor ground.

They stay as options because a world that did not ask for them does not change at all, and because later rules can build on them.

## A ground you can measure

**The soil itself turns pale**, so a used-up place can be seen without switching on a layer. It follows the real richness and is drawn only with `on`: with `watch` nobody feels the ground, so a pale patch would mean nothing. The user has not judged this look yet.

**`watch` exists for the comparison.** It wears the ground and lets nobody feel it. Without it you could not tell what the ground did from what the family would have done anyway.

**The same seed gives the same start.** Of the three places a piece can choose from, the first comes from the world's own random stream and the other two from the ground's. So the founders of `off`, `watch` and `on` stand at the same spots.

**Three places and one draw.** The choice between them and the chance to fail are one random number. Fresh ground then loses nothing by the rule itself, and every compiler takes the same step.

**Recovery is a straight line.** The setting `balance` is then exactly the richness that even grazing holds, which a test can check.

## What counts as use

**A meal counts against the whole food supply, the FOOD rule included.** So evenly grazed ground settles at the same richness for every share of food, and more food stays more food.

**The world remembers where each piece came from.** The place does not tell: wild food falls inside a field too. Food from your hand comes from outside and wears nothing. A field gives the same number of pieces at any share, so its food always wears one ordinary meal.

**Smoke wears every cell it touches, by the full amount.** Wear by the covered part would need the area of a circle inside a square, and with it arcsines, which [differ between compilers](Evo-contracts#the-same-seed-the-same-world). The price is that with wider cells a little smoke wears a whole cell.

**A piece whose places all lie in a wall is lost**, but not counted as refused by the ground: a wall is no poor soil.

## Places that differ

**The rift is rich and heals slowly.** It should be a find and not the best field forever, which it would be at the ordinary pace.

**Of the pace, only healing follows the place.** If wear were scaled as well, the difference would cancel out. And if fed ground faded faster at the river, the bank would take away more than a fire gives.

**The poor maze is a guess that costs lives.** Its own richness kills families there even when nothing wears, so look at it apart when these numbers are tuned.

## Seasons move food and add none

**Each piece asks the season at its own point.** The world proposes as much as in high summer, and each piece stays with the chance of its place. One rate for the whole world would give north and south the same season.

**Around creatures the season is divided by their mean.** Creatures gather in summer, and without this the open world got 1.2 times its yearly food. The price is a group without a home that feels no winter. Homes and the ground of the start are fixed places and need no correction.

**Fields, stores and the hand ignore the season**, or winter would be no reason to farm.

**A stored world gains a layer but never changes one.** You can add a ground or seasons to an older world, for example to that of the release. Dropping or switching one would lose what the world had become, so that is refused, as it is for the ecology.
