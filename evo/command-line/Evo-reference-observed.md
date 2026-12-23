# Observed runs: writing down what happens in Evo

When a run without a window ends, its census is a few lines on a screen, and the story is gone. An observed run writes the story down: who was born to whom, who died and why, what each tribe knew and built. You can then ask questions afterwards that you had not thought of before.

## Table of contents

- [Making one](#making-one)
- [The files](#the-files)
- [One line per creature](#one-line-per-creature)
- [One line per tribe](#one-line-per-tribe)
- [One line per camp and event](#one-line-per-camp-and-event)
- [One line per trip](#one-line-per-trip)
- [The books of energy](#the-books-of-energy)
- [The ground and the season](#the-ground-and-the-season)
- [The carcasses](#the-carcasses)
- [What always holds](#what-always-holds)

[The command line](Evo-reference) · [Evo](Evo) · [Documentation index](Home)

## Making one

```sh
kinetra_evo --open-world --seconds 7200 --observe observed
```

That writes two simulated hours of the release's world to the folder `observed`, about 4 MB, and costs almost no extra time. To observe many seeds at once and sum them up, use [observe_seeds.py](Tools-evo_observe).

It works with a run without a window, a run in a window, and one that is [steered by a program or replayed](Evo-reference-control). It does not work with a film, a tournament or a school being held. In a window the run ends when you close it. Go back to the launcher's menu, and the next session is not observed.

RESTART begins a new world, and a new folder: the first free one of `observed-2`, `observed-3` and so on. Nothing that was measured is lost. If that folder cannot be made, the restart is refused.

You may read the files while the run is going. Every line is written whole and at once, so you never find half a line.

## The files

| File | When it gets a line |
| --- | --- |
| `run.json` | Once, at the start: seed, habitat, rules and the names of the tribes |
| `lineage.jsonl` | A creature is there at the start, is born, walks in or dies |
| `events.jsonl` | Something happens that the chronicle tells |
| `tribes.jsonl` | Every simulated minute and at the end, for each tribe and role |
| `camps.jsonl` | At the same moments, for each camp |
| `trips.jsonl` | Where a river lies: a grazer picks up its first stone across. Empty elsewhere |
| `ledger.jsonl` | Only with plants under a star: the books, at the same moments |
| `ground.jsonl` | Only with a ground that wears or with seasons: both, at the same moments |
| `carcasses.jsonl` | Only with carcasses: one line, at the same moments |

A `.jsonl` file holds one JSON object per line. `tick` counts from the beginning of the world, so a stored world that goes on also goes on counting. What a field means changes only together with `format` in `run.json`. That file also holds the rules a reader needs, such as the drift options, the lifespan and the length of a tick. If the run began with [rules that were changed](Evo-rules), `rules` holds those.

## One line per creature

`lineage.jsonl` has a line with `event` `present`, `born`, `founded` or `died`, each with the creature's `id`. The first three carry its `parent` (a founder is its own), `tribe`, `role`, `generation` and `know_how`. A death carries its `cause`, `age`, what it had `eaten`, its number of `children` and its `know_how`.

The cause is `starved`, `aged` or `caught`, or `left` for a hunter of the night at dawn.

Because every line names its parent, you can walk from any creature back to one that lived at the start. Know-how is a list of crafts in the order of the ladder: `fire`, `building`, `farming`, `wheel`, `smelting`, `engine`, `mining`, and last `across` for one that knows the ford.

## One line per tribe

`tribes.jsonl` says each minute how a tribe is doing. Its fields come in four groups:

- **How many:** `living`, and since the line before `births`, `founded`, `starved`, `aged` and `caught`.
- **How they are:** mean `energy`, mean `generation` and `max_generation`, and `eaten`, the food (for hunters the grazers) taken by the living and by all who died while the run was observed.
- **What they are made of:** the mean of each gene beside the brain (`size` with its `size_spread`, `elongation`, `boldness`, `curiosity`, `sociability`), the mean factors `mutation_chance` and `mutation_strength`, and `time_constant`, how long their hidden units remember. With nobody living these are the ordinary values.
- **For grazers, what they have:** `knowing` (how many know each craft), mean `diligence`, `camps`, `fires`, and `territory`, the area of the 8 by 8 unit cells in which a grazer of the tribe stands.

A tribe that has died out keeps its line, with nobody living. So every tribe that ever lived has a line at every moment, which makes comparing easy.

## One line per camp and event

`camps.jsonl` gives each camp's place `x` and `y`, its tribe, and what stands there: `hearth`, `fire`, `huts`, `field`, `carts`, `kiln`, `engine`, `mine`, `metal` and the `stock` of wood and stone. `camp` is its place in the list, and that number shifts when an earlier camp is left. Use the position to follow one camp.

`events.jsonl` has a `kind`: `camp_founded`, `camp_left`, `craft_found`, `fire_lit`, `fire_out` or `built`; with nights also `night_lit`, `night_dark` and `died_in_night`; with a river `crossed`; and in the [large world](Evo-habitats-regions#reaching-a-place) `reached`, with the `place`. A craft that is found or built is named in `craft`.

Why did the number of creatures jump? Perhaps somebody moved a slider. Each [changed rule](Evo-rules) is a line with `kind` `rule_changed`, the `rule`, its new `value` and the world's `own`. RESET writes one for each rule it puts back.

## One line per trip

A line of `trips.jsonl` tells how a grazer on [the river](Evo-habitats-river) reached the stone: `walked`, the length it walked; `shortest`, the shortest possible walk; which `ford` it took; and whether it already `knew` the way. Shortest divided by walked says how direct it was.

`turns` counts how often it set out for the ford and gave up again. If it set out and arrived, `set_out_tick`, `set_out_walked` and `set_out_shortest` say when it did so for the last time, how far it had walked by then, and the shortest walk from there. Only trips that reached the stone are in the file.

For the first eight trips of each generation there is also a `path`, a point every half second, at most 240 of them.

## The books of energy

`ledger.jsonl` holds the books of [a world under a star](Evo-bodies-and-ecology-plants#books-that-balance): the energy in each level (`stocks`), the nutrients (`grains`), what passed between them since the line before (`flows`), and the share each level took from the one below (`efficiency`). That share is empty when the level below took in nothing, as happens at night. Among the flows are the `light` the plants took, what grazers had `eaten` and hunters `caught`, what each level turned into heat (`respired` for plants, `grazer_heat`, `hunter_heat`), and what `died` into the litter. [observatory.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/observatory.cpp) lists every field by name.

## The ground and the season

`ground.jsonl` tells how [the ground and the year](Evo-ground) stand. The field `of` says what a line is about:

- **`tribe`:** the mean richness under its `grazers` and at its `camps`, and the `season` in the middle of its grazers. A value is `null` where there is nobody, or no camp.
- **`place`**, in the large world only: the mean `richness` of the cells that belong to the `place`, and its `season`. The near bank counts for the river and not for the meadow.
- **`world`**, with a ground only: how many cells are `worn` and `fed`, the pieces that poor ground refused so far (`barren`), and `poorest_changed`, the lowest richness among the changed cells, or 1 if none is below 1. An untouched large world says 1 there, although its maze stands at 0.6; for the poorest ground, read the lines of the places.

A richness or season of 1 is ordinary. Without a ground the lines have no richness, and without seasons no season. `run.json` holds the numbers of both layers.

## The carcasses

`carcasses.jsonl` tells what [the dead leave behind](Evo-carcasses-and-growth). `lying` is how many bodies lie there at that moment, split by cause into `starved`, `aged` and `caught`, and `held` is the energy still in them. The other four count since the line before: `laid`, what the new dead left; `eaten_by_hunters` and `eaten_by_grazers`; and `returned`, what faded into the ground. `run.json` holds the numbers of the carcasses, and those of growth when children grow.

## What always holds

- **Watching changes nothing.** The observatory sees the world as read-only, and a test compares an observed run with the same one unobserved.
- **The same world writes the same files**, down to the last digit.
- **The observatory itself opens no file.** It hands each line to an `ObservationSink`, which `kinetra_evo` connects to a folder and a test to memory. The sink hears of each file before its first line, so a file without lines still exists, and closing it reports a write that failed. The interface is in [observatory.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/observatory.h).
