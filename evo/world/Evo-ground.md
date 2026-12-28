# Evo's ground that wears, and its seasons

In an ordinary world of Evo, food falls at the same rate forever. A family can camp on one spot for an hour, and that spot is as good as on the first day. Two options change that: a ground that gets poorer where it is used, and a year in which food comes and goes. Both are off in every world until you ask for them. This page tells what each does to the food, and what it leaves alone.

## Table of contents

- [Asking for them](#asking-for-them)
- [A ground that wears](#a-ground-that-wears)
- [What wears it and what feeds it](#what-wears-it-and-what-feeds-it)
- [How the ground decides where food falls](#how-the-ground-decides-where-food-falls)
- [Places with a ground of their own](#places-with-a-ground-of-their-own)
- [A year](#a-year)
- [What always holds](#what-always-holds)

[Habitats](Evo-habitats) · [Evo](Evo) · [Documentation index](Home)

## Asking for them

```sh
kinetra_evo --graduates --settle --one-founder --habitat regions --ground on
kinetra_evo --graduates --settle --habitat open --ground on --seasons on
```

The options work apart or together, in every habitat, as long as food falls in pieces. No launcher card uses them. With `--ground on` the window [shows poor soil pale and rich soil with grass](Evo-window-traces#the-soil), and LAB gives each cell's richness in percent. It does not show the season, nor what `watch` has worn. For those, let an [observed run](Evo-reference-observed-layers#the-ground-and-the-season) write it down.

They are off because worn ground cost families their lives and did not make them move on ([what was measured](Evo-findings#worn-ground-and-seasons)). Why they work as they do is with the [decisions](Evo-decisions-world-ground).

## A ground that wears

The ground is a map of square cells, 8 units wide. Each has a *richness*: 1 is ordinary, 0 is bare, and 1.5 is the most a cell can hold. Once a second every changed cell moves back toward its own richness in a straight line. Bare ground is ordinary again after 300 seconds, and the richest ground after 150.

There are two ways to switch it on:

- **`--ground on`** lets food follow the ground.
- **`--ground watch`** wears the ground in the same way, but food and fields ignore it. The world is then exactly the one without a ground. That makes it the control: you can see how much a family *would* have worn.

## What wears it and what feeds it

```mermaid
flowchart LR
    Meal["A meal"] -->|wears| Cell["Richness of a cell"]
    Feet -->|wear| Cell
    Kiln["Smoke of a working kiln"] -->|wears| Cell
    Fire["Ash of a burning fire"] -->|feeds| Cell
    Dead["A carcass"] -->|feeds| Cell
    Rest["Rest"] -->|"back to its own richness"| Cell
    Cell -->|"on: where food falls"| Food
    Cell -->|"on: how fast it ripens"| Field
```

*Takeaway:* a camp both takes and gives, and only with `on` does the ground answer.

**A meal** wears the cell where the food lay. The amount is chosen so that a meadow whose food is all eaten, evenly, just keeps up. Ground gets poor where a family eats more than that share. In a world of sparse food each piece therefore wears more. If you turn down the [FOOD rule](Evo-rules), a wild piece wears more in proportion, so the balance stays the same. A piece from a field or from the store beyond a gate always wears one ordinary meal, and food from your hand wears nothing.

**Feet, smoke and ash** are counted in seconds of recovery. Each creature in a cell takes back a fifth, so five of them stop it from healing and six wear it. A working kiln takes one and a half in every cell its smoke touches. A burning fire gives one and a half to the cell of its camp, so that cell can become richer than ordinary.

**A carcass**, in a world [where the dead lie](Evo-carcasses-and-growth#what-returns-to-the-ground), feeds the cell under it a little each second.

## How the ground decides where food falls

With `on`, each new piece draws three places instead of one and takes one of them, a rich one more often than a poor one. If the three together are poorer than ordinary ground, the piece may also fail to grow, and the poorer they are, the likelier. So fresh ground loses nothing, bare ground grows nothing, and rich ground draws food toward it without adding any.

A field ripens at the pace of its cell: slower on worn ground, faster on fed ground. Food [in patches](Evo-habitats#food-in-patches) draws its three places inside the patch. A piece that the ground refuses still counts as one the patch has grown, so a worn patch moves on.

## Places with a ground of their own

The [large world](Evo-habitats-regions) is not equally good everywhere:

| Place | Own richness | Heals |
| --- | ---: | --- |
| Meadow, and the open ground around | 1 | At the ordinary pace |
| Maze | 0.6 | At the ordinary pace |
| Rift | 1.5 | At a quarter of the pace |
| Within 16 units of the river, on both banks | 1 | Twice as fast |

The land behind the gate has lain fallow: rich, but what is eaten there stays gone for long. The bank can bear more use than any other place. The pace of a place holds only for worn ground. Fed ground fades equally fast everywhere, and a meal, a foot or a fire counts the same everywhere. Other worlds have no such places.

## A year

With `--seasons on` a year lasts 1,200 seconds, which is four days with their nights. Food that grows wild rises to one and a half times the ordinary amount in summer and falls to half in winter, in straight lines. North and south take turns: places 160 units apart have opposite seasons, and at 320 units it is the same season again. A run begins at the height of the meadow with an ordinary amount, on the way to summer, so founders there meet no winter in their first ten minutes.

**A fixed place gets as much food in a year as without seasons.** Where food falls around creatures, as in the open world, that needs a correction, because creatures gather where it is summer. There the season at the piece is divided by the mean season of all living creatures. The price is that a group which lives together, without a home, feels no winter. In the large world this holds only for food that does not fall [around a home](Evo-habitats-regions#what-grows-where).

**Some food knows no season:** the pieces at the start, a field, the store beyond a gate, and what your hand gives. A field that feeds you in winter is a reason to farm.

One case is not evened out. With `--patches` in an open world, or in the large world after the first fire, new patches start around creatures and so follow them into summer. By calculation that gives about 1.2 times the yearly food.

## What always holds

- **Off changes nothing.** A world without the options draws no number for them and writes the same file as ever.
- **`watch` changes nothing** in the world but the ground itself. With one seed, the founders of `off`, `watch` and `on` also start at the same spots.
- **The ground chooses first, then the season.** A piece that the season refuses counts nowhere: not as refused by poor ground, not toward a patch, and no other piece makes room for it.
- **Only changed cells are kept.** A cell that is back at its own richness is forgotten, also in a [stored world](Evo-reference-files-versions#ground-carcasses-roads-and-stores).
- **The highest richness is never below that of any place**, or the settings are refused.
- **`--ecology flow` is refused**, because its plants have a [soil and a day of their own](Evo-bodies-and-ecology-plants). Schools and tournaments do not take the options either.

The numbers are fields of `GroundSettings` in [ground.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ground.h) and `ClimateSettings` in [climate.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/climate.h). They have no options. In a stored world you can change them by hand, on its line `layers`.
