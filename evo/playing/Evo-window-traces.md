# How Evo shows births, deaths and worn soil

A family grows from one creature to twenty and then shrinks again. Why? Creatures come and go all over the world, faster than you can follow. So every birth and every death leaves a trace that you can still read a little later, and in some worlds the soil shows where a family has lived too long. This page tells how to read those traces.

## Table of contents

- [The dead](#the-dead)
- [The newborn](#the-newborn)
- [The soil](#the-soil)
- [How rich exactly](#how-rich-exactly)
- [In the code](#in-the-code)

[Reading the world](Evo-window) · [Evo](Evo) · [Documentation index](Home)

## The dead

Where a creature dies, its body stays on the floor for a minute and slowly fades. Its rim and the small mark above it say why it died, in the colors of the [statistics](Evo-panels#the-statistics-sheet):

| Mark | Color | The creature |
| --- | --- | --- |
| An empty circle | Grey | Starved |
| An hourglass | Blue | Died of old age |
| Three scratches | Red | Was caught by a hunter |

Many circles around a camp mean that its food has run out. Creatures, food and camps are drawn over the bodies, so a body never hides the living.

**You see bodies in every world, but they are not food in every world.** Only [with carcasses](Evo-carcasses-and-growth), as in the launcher's four worlds of one family, can others eat from them. In its OPEN WORLD they cannot. There a body also gets fainter as it is eaten. One that is eaten empty stays, very faint, until its minute is over. Its card under `?` names the cause and says that nothing is left. From far away at night such a body is hard to find.

## The newborn

A child stands in a pale ring for its first three seconds. It is drawn at half its size and grows during the first fifth of its life, 18 seconds for an ordinary body. As long as it grows, a thin line joins it to each parent that still lives. In LAB a gold line takes its place when you follow the child or that parent, or when [BONDS](Evo-family-and-bonds#seeing-it-in-lab) is lit, and the layer FAMILY draws lines of its own.

**A small child is only drawn small**, unless the world has [growth](Evo-carcasses-and-growth#a-child-that-grows). Without it the child runs, eats and bumps into others as a grown creature does. Founders and newcomers that walk in are grown from the start.

## The soil

In a world started with [`--ground on`](Evo-ground) the soil itself tells how rich it is. The paler it is, the less food falls there. A camp that stays long in one place gets a pale patch around it, which heals when the family leaves. The maze is pale before anyone has been there, because its soil is poor by nature.

Where the soil is richer than ordinary, and than its place is by nature, *grass* grows: the richer, the more blades. The ash of fires feeds the soil, and so do bodies in a world with carcasses. Grass therefore never promises food that will not come.

In all other worlds, all five of the launcher and those with `--ground watch` among them, the floor looks the same everywhere and a body leaves no grass.

## How rich exactly

With the ground on, the SEE row of [LAB](Evo-playing#two-views-play-and-lab) has one more button at its end, GROUND. It draws the cells of the ground with a number in each, and a legend by the buttons:

| Percent | Name in the legend |
| ---: | --- |
| 0 | WORN OUT |
| 33 | WORN |
| 67 | THIN |
| 100 | ORDINARY |
| 150 | RICH, the most a cell can hold |

When you zoom out, cells join until a number fits, and the number is then their average.

To see worn soil, let a crowded meadow run for ten minutes:

```sh
kinetra_evo --habitat meadow --settle --graduates --ground on --seed 1
```

In the open world a hundred creatures spread over so much land that they hardly wear it.

## In the code

- **What happened** is kept without a window by `BirthsDeaths` in [births_deaths.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/births_deaths.h). It only reads the world, after every tick. `Application::bodies()` gives the world's own carcasses, or pictures of them in a world that has none; both are drawn by the same code.
- **What to draw** is worked out as data in [presentation/births_deaths.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/births_deaths.h), so the picture and the explain cards use the same shapes. The richness of the soil comes from `richness_grid()` in [overlays.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/overlays.h).
- **The look** has its numbers, colors and times together in [births_deaths_look.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/births_deaths_look.h) and [ground_look.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/ground_look.h). Change them there and nowhere else.
- **Cards follow the order of drawing.** Of two things at one height, the one registered last answers the pointer. Register something new on the floor at the point where `WorldDrawing::draw_ground` draws it, or a ford or a camp takes its card.
