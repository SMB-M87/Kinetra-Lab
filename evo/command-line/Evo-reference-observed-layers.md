# What an observed run says about ground, bodies, roads and stores

Some options give a world a layer of its own: soil that wears, a year, bodies that feed others, roads, stores. An observed run writes a file about each of them, one or more lines every simulated minute. This page tells what their fields mean. A world without the option has no such file.

## Table of contents

- [The ground and the season](#the-ground-and-the-season)
- [The carcasses](#the-carcasses)
- [The roads](#the-roads)
- [The stores](#the-stores)

[Observed runs](Evo-reference-observed) · [The command line](Evo-reference) · [Documentation index](Home)

## The ground and the season

`ground.jsonl` tells how [the ground and the year](Evo-ground) stand. The field `of` says what a line is about:

- **`tribe`:** the mean richness under its `grazers` and at its `camps`, and the `season` in the middle of its grazers. A value is `null` where there is nobody, or no camp.
- **`place`**, in the large world only: the mean `richness` of the cells that belong to the `place`, and its `season`. The near bank counts for the river and not for the meadow.
- **`world`**, with a ground only: how many cells are `worn` and `fed`, the pieces that poor ground refused so far (`barren`), and `poorest_changed`, the lowest richness among the changed cells, or 1 if none is below 1. An untouched large world says 1 there, although its maze stands at 0.6; for the poorest ground, read the lines of the places.

A richness or season of 1 is ordinary. Without a ground the lines have no richness, and without seasons no season. `run.json` holds the numbers of both layers.

## The carcasses

`carcasses.jsonl` tells what [the dead leave behind](Evo-carcasses-and-growth). `lying` is how many bodies lie there at that moment, split by cause into `starved`, `aged` and `caught`, and `held` is the energy still in them. The other four count since the line before: `laid`, what the new dead left; `eaten_by_hunters` and `eaten_by_grazers`; and `returned`, what faded into the ground. `run.json` holds the numbers of the carcasses, and those of growth when children grow.

## The roads

`roads.jsonl` tells how far [the roads](Evo-roads-and-stores) have come, also with `--roads watch`, where nobody follows them.

- **Squares:** `worn` are those with any wear, `road` those worn enough to be road, and `largest` is the size of the largest group of road squares that touch each other.
- **Camps:** `camps` counts all of them and `linked` those from which a road reaches another camp. `linked_share` is the one divided by the other.
- **Walking**, since the line before: `loaded_distance` is how far grazers walked home with a load outside the camps, and `on_road_share` which part of that was on road.

A share is `null` where there is nothing to divide by. Always read a share against a run with `--roads watch` on the same seed, because ground that is only trodden links camps too. In a meadow `linked_share` is 1 either way, so look at `on_road_share` there. To average that over a run, weigh each line by its `loaded_distance`.

## The stores

`stores.jsonl` tells what the stores hold and what carts bring from them. `camps` and `stores` count both, and `stock` is the wood and stone in all camps that have a store. `hauling` is how many grazers have a haul under way at that moment.

The last two count since the line before. `hauls` is the number of loads that set out, and `hauled` the pieces they laid down at another camp. A load that comes back to the store it left counts in the first and not in the second.

`run.json` holds the numbers of both layers, under `roads` and `stores`.
