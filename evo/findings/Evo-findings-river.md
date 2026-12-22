# Do Evo's creatures learn the ford?

On the river map all stone lies on the other side, and there are two places to cross: a narrow ford near the straight line, and a wide one. The hope was a beautiful picture, in which the twelfth generation walks straight to the ford where the first one wandered. The measurement says no. Creatures that know the way do walk better, but the knowledge spreads so fast that one generation does not differ from the next.

## Table of contents

- [How a trip is measured](#how-a-trip-is-measured)
- [The river and its fords](#the-river-and-its-fords)
- [Why generations do not differ](#why-generations-do-not-differ)
- [Hunger before the way across](#hunger-before-the-way-across)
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

**The trip lost its advantage.** Knowers now walk no more directly than anyone else. A likely cause is that a grazer sets out from where it got fed and not from its camp. That was not checked.

## Then and now in the large world

*May the picture of "then and now" be drawn there?* It would show the trails of generation 1 beside those of the latest generation. Four thresholds were written into the script before the run. It covered seeds 1 to 150, ten minutes each, and each seed once more with `--no-across`, on 2026-12-22:

| Rule | River start | Needed |
| --- | --- | --- |
| Enough trips for a picture | 23 seeds | 75 |
| Now at least 1.5 times as direct as then | 23 of 23 | 80% |
| Now looks straight: median directness | 0.655 | 0.70 |
| It is learned: median gain over the control | 0.000 | 0.10 |

**No.** Only the second rule was met, and it had to be: generation 1 needs no stone, so its trails never arrive and score 0. Knowing the way did not make the walk straighter. A line's first five trips scored 0.663 and its last five 0.657. The meadow start gave the same answer.

Families do cross: 141 of 150 made a trip, 838 in all. What is missing is a later generation that does it better.

## What is still open

- **Compare something else than generations**: a line's trips before its camp knows a ford against those after.
- **Lower the bar**, for instance to the energy a grazer works from. Fed grazers would cross more often, and perhaps keep the better trip. The strict bar was chosen because not losing lines came first.

Until one of these meets the four rules, Evo shows no "then and now" picture. The [reasons behind the map](Evo-decisions-settling#the-river) are with the decisions.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river -- --graduates --settle --one-founder --habitat river
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river-control -- --graduates --settle --one-founder --habitat river --no-across
tools/evo_observe/ford.py /tmp/river
tools/evo_observe/ford.py /tmp/river-control
tools/evo_observe/pace.py /tmp/river
```

[Do later generations know the way?](Tools-evo_observe-studies#may-then-and-now-be-drawn) has the commands for the large world.

To compare two builds, copy the `kinetra_evo` of each aside and pass it with `--program`. Leave the sources alone while a run is going.
