# Three studies of one family in Evo

Evo can start with a single creature. From then on everything depends on its descendants, so one lucky run proves little. Three scripts read a set of runs that you have already made and each answers one question: how fast does the family learn, does it survive the night, and do its grandchildren know the way better than it did? A fourth compares whole worlds: which tribe lasts, and how far does a family come?

## Table of contents

- [How fast does the family get on?](#how-fast-does-the-family-get-on)
- [Does it survive the night?](#does-it-survive-the-night)
- [Do later generations know the way?](#do-later-generations-know-the-way)
- [May then and now be drawn?](#may-then-and-now-be-drawn)
- [Which tribe lasts, and how far does a family come?](#which-tribe-lasts-and-how-far-does-a-family-come)

[Observing Evo on many seeds](Tools-evo_observe) · [Documentation index](Home)

The scripts only read; they play nothing themselves. Each needs runs made by the [observing script](Tools-evo_observe) first, as shown with each question. The examples use the small worlds; add `--habitat regions` and a `--start` for the [large one](Evo-habitats-regions).

A seed that was stopped before its end still takes part in the first three studies, with [every whole line it wrote](Tools-evo_observe#how-it-works). Their tables do not mark it, so a step it had no time to reach looks like one the family never reached. Look in `summary.md` for seeds with the status `timeout` or `failed` before you trust the totals. `fates.py` counts finished seeds only.

## How fast does the family get on?

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/pace -- --graduates --settle --one-founder
tools/evo_observe/pace.py /tmp/pace
```

A family climbs a ladder: a first child, a camp, a fire, a hut, a field. `pace.py` prints for each seed at which second it reached each step, and in which generation. It also gives the number of creatures alive after 1, 4 and 10 minutes, and how the run ended. Below that it gives the middle value and the range over all seeds.

| Step | Counts from |
| --- | --- |
| CHILD | The first birth |
| CAMP | The first camp founded |
| FIRE | The first fire that burns, not one that was only found |
| HUT, FIELD | The first building, and the first field |

Two goals are checked as well: fire before the first night, and a hut within ten minutes. `--night` (240 seconds) and `--deadline` (600 seconds) change what counts as in time.

The generation is that of the youngest branch born by then. Evo does not record *who* discovered a craft, so the discoverer may be older than the number suggests.

## Does it survive the night?

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/night -- --graduates --settle --one-founder
tools/evo_observe/night.py /tmp/night
```

At night hunters come, and a fire keeps them off. `night.py` follows each night of each seed: was a fire burning when it got dark, how many creatures were alive then, how many were caught, and how many saw the morning. Then it compares the nights with a fire at nightfall and those without: which share of the creatures was caught?

Births during the night count toward that share. A hunter that leaves in the morning is not counted as a death in the family.

What this showed is in [Evo's findings](Evo-findings-night#night-and-day-for-one-line).

## Do later generations know the way?

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river -- --graduates --settle --one-founder --habitat river
tools/evo_observe/ford.py /tmp/river
```

On the river map, stones lie on the far bank and only two shallow places, *fords*, lead across. Evo records every walk of a creature from its camp, or from where it was born, to the first stone it picks up there. `ford.py` asks whether later generations walk more directly than early ones.

*Directness* is the shortest possible walk through a ford divided by the walk it really made. A creature that goes straight there scores 1; one that walks twice as far scores 0.5.

For each seed the script compares the earliest generation with enough trips, *then*, with the latest, *now*. The family has learned the way when all of these hold:

- *then* and *now* are different generations;
- *now* is at least one and a half times as direct as *then*;
- more than half of the trips of *now* go through the narrow ford.

`--least` sets how many trips a generation needs to count (3), and `--factor` how much more direct it must be (1.5). The script uses the middle value of the trips and not the average, so that one creature that got lost does not spoil the picture.

It also splits the trips by who knew the way across, which Evo calls ACROSS, and who did not. Creatures teach each other this at the fire, and that could explain the gain by itself, so for a fair check make the runs once more with `--no-across`, where nobody learns it, and compare.

Because knowledge spreads faster than generations pass, the script also splits a family's trips at the moment its camp first knew a ford. It reports the trips before and after, on how many of them the creature set out for the ford, how direct it was from there, and how often it turned back. To compare the trips after with the other runs, seed by seed, add `--control` with their folder: the last line of the report has the gain and the chance that it is luck.

The results are in [Evo's findings](Evo-findings-river#the-river-and-its-fords).

## May then and now be drawn?

```sh
tools/evo_observe/observe_seeds.py --seeds 1-150 --seconds 600 --output /tmp/run -- --graduates --settle --one-founder --habitat regions --start river --carcasses off
tools/evo_observe/observe_seeds.py --seeds 1-150 --seconds 600 --output /tmp/control -- --graduates --settle --one-founder --habitat regions --start river --carcasses off --no-across
tools/evo_observe/ford.py /tmp/run --control /tmp/control
```

A picture of generation 1's trails beside the latest generation's would tell the player "look what they learned". That must be true for most families, and not only for a lucky one. With `--control`, `ford.py` decides it by four fixed rules, comparing each seed with the same seed in a world where nobody can learn the way.

*Then* is the first eight grazers of generation 1, each scored by its first trip, or 0 when it never got to the stone. *Now* is the first eight trips of the latest generation with at least three. A group scores its median directness.

| Rule | Met when |
| --- | --- |
| There is a picture | At least 75 of 150 seeds have both groups |
| It differs | *Now* is at least 1.5 times *then* on 80% of those |
| It looks straight | The median of *now* is at least 0.70 |
| It is learned | *Now* beats the control by 0.10 in the middle, over at least 40 pairs of seeds, with less than 1% chance that it is luck |

The runs leave out the [carcasses](Evo-carcasses-and-growth) that such a world has by default, because the thresholds were fixed without them. The thresholds stand in the script, so they cannot follow the result, and `--least` and `--factor` are refused here. All four rules must hold. The script does not notice a run that failed, so check first that both observing runs ended without an error. The [answer so far](Evo-findings-river#then-and-now-in-the-large-world) is no.

## Which tribe lasts, and how far does a family come?

```sh
tools/evo_observe/experiments.py --output /tmp/fates tools/evo_observe/examples/v0_3_0/control.json
tools/evo_observe/fates.py /tmp/fates/runs/*
```

Give `fates.py` the folder of each world, from either of the scripts that play. It begins with one line per world: the means of its seeds. Two folders of the same name, such as one world before and after a change, are named with the folder above them. Seeds that did not finish are named and count in no figure; a world of which none finished stays in the report with 0 seeds. What follows depends on how the world began.

**Several tribes.** For each seed and tribe you see the living every ten minutes, how many of them knew fire, and when the tribe was gone. A tribe *lasted* when it is the only one alive at the end. The script counts how often each did so, and compares it with the others in the first ten minutes. If it was the highest of all in some measure on nearly every seed, that measure may tell early who will last. It does not prove why. A last table tells how each tribe began: its living after 1, 2, 5 and 10 minutes and its children on 100 pieces of food, with the number of seeds on which it was the highest. Below it stands how often another tribe became the largest.

**One founder.** A table counts how many families reach each step, with the median minute, and one line per seed shows its whole climb. RIVER is the river in sight and ACROSS the first stone from its far bank. A family that starts at the river sees it from minute 0. No recording says so, and the script reads the start from `setup.json`; a folder without that file, from before 2026-12-29, counts no RIVER for such a start. On another map than the large world, such as the river map, nothing records when the river comes in sight, and RIVER is left out. CART comes from the printed report of a run, because the recordings hold no event for it.
