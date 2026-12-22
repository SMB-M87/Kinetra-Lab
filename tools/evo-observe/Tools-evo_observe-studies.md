# Three studies of one family in Evo

Evo can start with a single creature. From then on everything depends on its descendants, so one lucky run proves little. Three scripts read a set of runs that you have already made and each answers one question: how fast does the family learn, does it survive the night, and do its grandchildren know the way better than it did?

## Table of contents

- [How fast does the family get on?](#how-fast-does-the-family-get-on)
- [Does it survive the night?](#does-it-survive-the-night)
- [Do later generations know the way?](#do-later-generations-know-the-way)

[Observing Evo on many seeds](Tools-evo_observe) · [Documentation index](Home)

The scripts only read; they play nothing themselves. Each needs runs made by the [observing script](Tools-evo_observe) first, as shown with each question.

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

It also splits the trips by who knew the way across, which Evo calls ACROSS, and who did not. Creatures teach each other this at the fire, and that could explain the gain by itself, so for a fair check make the runs once more with `--no-across`, where nobody learns it, and compare. The results are in [Evo's findings](Evo-findings-river#the-river-and-its-fords).
