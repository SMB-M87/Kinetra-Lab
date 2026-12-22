# Do Evo's creatures learn the ford?

On the river map all stone lies on the other side, and there are two places to cross: a narrow ford near the straight line, and a wide one. The hope was a beautiful picture, in which the twelfth generation walks straight to the ford where the first one wandered. The measurement says: half. A family whose camp knows a ford walks straighter to the stone than one that cannot learn it. But the knowledge spreads so fast that one generation does not differ from the next.

## Table of contents

- [How a trip is measured](#how-a-trip-is-measured)
- [The river and its fords](#the-river-and-its-fords)
- [Why generations do not differ](#why-generations-do-not-differ)
- [Hunger before the way across](#hunger-before-the-way-across)
- [A bar that nobody reached](#a-bar-that-nobody-reached)
- [Then and now in the large world](#then-and-now-in-the-large-world)
- [What is still open](#what-is-still-open)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## How a trip is measured

A *trip* runs from a grazer's camp, or its birth, to the first stone it picks up on the far bank. Its *directness* is the shortest possible walk through either ford divided by the walk it made, so at most 1.

A grazer that has brought stone home knows the way, called ACROSS, and others learn it at the fire. The control is the same world with `--no-across`, in which nobody can learn it.

For each seed, the earliest generation with at least 3 trips is compared with the latest. A line has *learned the ford* when the latest is at least one and a half times as direct and mostly takes the narrow ford.

The first runs were made on 2026-12-20, on seeds 1 to 10, 600 simulated seconds each, with one founder.

## The river and its fords

*Does a later generation walk more directly?* On none of the ten seeds, with ACROSS or without. Only 3 seeds even had two different generations to compare: directness went from 0.81 to 0.71, from 0.69 to 0.74 and from 0.84 to 0.59.

*Does knowing the way help?* In this first measurement it did:

| Trips by | Trips | Directness | Time to the stone | Narrow ford |
| --- | ---: | ---: | ---: | ---: |
| Grazers that knew ACROSS | 103 | 0.77 | 15 s | 81% |
| Grazers that did not, same world | 25 | 0.65 | 23 s | 68% |
| The control | 103 | 0.58 | 25 s | 50% |

So the picture the numbers support is not "generation 1 against generation 12" but "with the knowledge against without".

It had a price. Three of the ten lines died out, against one in the control.

## Why generations do not differ

Generation 1 never crosses. The founder starts with the three stones for a hearth, so the first trip comes when the family wants a hut, in generation 7 to 11.

From then on ACROSS spreads at the fire within a generation or two. The earliest generation with three trips therefore already knows the ford, and "then" and "now" are the same creatures, or their children.

There are also few trips. Stone is wanted only for huts and later crafts, so a line makes at most 22 in ten minutes and at most 5 per generation.

## Hunger before the way across

*Why did the lines die, and can that be repaired?* A grazer that knew ACROSS went for stone also when it was hungry, and starved on the way. The new rule: with empty hands it sets out only when it has the energy to breed. A grazer that carries stone home may go on. The same seeds, before and after:

| | Before | After | Control |
| --- | --- | --- | --- |
| Lines that died out | 3 of 10 | 1 of 10 | 1 of 10 |
| Mean living at the end | 13.3 | 26.9 | 18.5 |
| Trips in all | 128 | 107 | 103 |
| Directness of those who know | 0.77 | 0.60 | 0.58 |
| Their narrow ford | 81% | 55% | 50% |
| Fire, hut and field in time | 9, 8 and 7 | 9, 9 and 9 | 9, 9 and 7 |
| Learned the ford | 0 of 10 | 0 of 10 | 0 of 10 |

The control did not change, as it should not: the rule acts only on those who know the way. Its "knowers" are its ordinary trips.

**The lines live.** The one line that still dies is the same as in the control, and it dies before any trip. Families now end larger than without ACROSS.

**The trip lost its advantage.** Knowers walked no more directly than anyone else. The next section tells why.

## A bar that nobody reached

*Why did knowing the way no longer help?* Because nobody used it. A grazer with the energy to breed has its child at once, and drops to half that energy before it decides where to go. On seeds 1 to 75, not one of 337 trips by a knower had set out for the ford.

The [rule that holds today](Evo-decisions-settling#learning-the-way-across) asks for less: 0.8 of a child's energy to leave the camp, and 0.48 on the way. It was chosen on seeds 1 to 150 and then tried on 150 seeds that had no part in the choice, 451 to 600, on 2026-12-22. The table has the trips made after a line's camp knew a ford:

| | Control | With ACROSS |
| --- | ---: | ---: |
| Trips | 905 | 1,264 |
| Directness | 0.61 | 0.70 |
| Time to the stone | 21 s | 17 s |
| Narrow ford | 50% | 50% |
| Lines that died out | 37 of 150 | 38 of 150 |
| Mean living | 16.5 | 16.0 |

**Knowing the way helps, and costs no lines.** On 56 of the 84 seeds that can be compared, the line walked straighter than its control (p = 0.0015), by 0.08 in the middle. From the moment a grazer last set out for the ford, its directness is 0.87.

**The narrow ford is not learned.** Half the trips still take the wide one, and those are less direct (0.64 against 0.78). A camp keeps the ford of its fastest trip, but its knowers walk only to the ford it knows, so the other one is seldom tried.

**Generations still do not differ**: on none of seeds 1 to 10 did a line learn the ford from one generation to the next.

## Then and now in the large world

*May the picture of "then and now" be drawn there?* It would show the trails of generation 1 beside those of the latest generation. Four thresholds were written into the script before the first run. It covered seeds 1 to 150, ten minutes each, and each seed once more with `--no-across`, on 2026-12-22. This is the answer under today's rule, from the river start:

| Rule | Result | Needed | Met |
| --- | --- | --- | --- |
| Enough trips for a picture | 53 seeds | 75 | no |
| Now at least 1.5 times as direct as then | on enough of them | 80% | yes |
| Now looks straight: median directness | 0.74 | 0.70 | yes |
| It is learned: median gain over the control | not shown | 0.10 | no |

**Not yet.** The second rule says little: generation 1 needs no stone, so its trails never arrive and score 0. What is missing is enough trips by a late generation, and a clear gain over the control in that generation.

Knowing the way does help here as well. The lines made 1,391 trips against the control's 850. After the camp knew a ford they were straighter on 49 of 73 seeds (p = 0.002), again by 0.08 in the middle. 19 lines died out, against 16 in the control.

## What is still open

- **More trips per generation.** On the river map only 96 of 834 generations made three trips or more, so few seeds can be compared at all. A rule that sends more grazers of one generation to the stone comes first.
- **Trying the other ford**, which the knowers of a camp seldom do.

Until the four rules are met, Evo shows no "then and now" picture. The [reasons behind the map](Evo-decisions-settling#the-river) are with the decisions.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river -- --graduates --settle --one-founder --habitat river
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river-control -- --graduates --settle --one-founder --habitat river --no-across
tools/evo_observe/ford.py /tmp/river
tools/evo_observe/ford.py /tmp/river-control
tools/evo_observe/ford.py /tmp/river --control /tmp/river-control
tools/evo_observe/pace.py /tmp/river
```

[Do later generations know the way?](Tools-evo_observe-studies#may-then-and-now-be-drawn) has the commands for the large world.

To compare two builds, copy the `kinetra_evo` of each aside and pass it with `--program`. Leave the sources alone while a run is going.
