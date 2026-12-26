# Evo's one large world and its four starts

A meadow, a maze, a land behind a gate and a river each ask something else of a creature. In the large world they lie together on one endless land, far enough apart that a family finds one after the other as it spreads. This page tells what lies where, which rules hold only here, and how a run at one place differs from a run at another.

## Table of contents

- [The four places](#the-four-places)
- [Four starts](#four-starts)
- [What grows where](#what-grows-where)
- [Walls and what lies behind them](#walls-and-what-lies-behind-them)
- [Reaching a place](#reaching-a-place)
- [What always holds](#what-always-holds)

[Habitats](Evo-habitats) · [Evo](Evo) · [Documentation index](Home)

## The four places

```mermaid
flowchart LR
    Rift["RIFT, in the west: a walled land with a gate in its east wall"] --- Meadow
    Maze["MAZE, in the north"] --- Meadow["MEADOW, in the middle"]
    Meadow --- River["RIVER, in the east: two fords, stone on the far bank"]
```

*Takeaway:* the meadow lies in the middle, and only the river is near it.

- **The meadow** is open ground, as in the small world of that name.
- **The maze** is 96 by 96 units of walls in alternating passages.
- **The rift** is a walled square of 64 by 64 units. Its gate opens after twelve separate bumps, and then a store of forty pieces of food appears inside.
- **The river** has no end: it runs over the whole height of the land, with [a narrow and a wide ford](Evo-habitats-river#the-map). All stone lies on its far bank.

Around and between them is the ground of the [open world](Evo-habitats#the-open-world), with its rocks. The places lie the same on every seed. What differs per seed is the founder, the rocks, and where food and wood fall.

## Four starts

Four of the launcher's cards are a place to begin. The world is the same behind each; only the fifth, OPEN WORLD, opens [another](Evo-schools-and-duels-world).

| Card | Begins | Good to know |
| --- | --- | --- |
| ONE LINE | In the meadow | The river is some 20 units away |
| MAZE | In the middle of the maze | Food behind a wall is not smelled |
| RIFT | Before the closed gate | Without help a family rarely gets to stone |
| RIVER | On the near bank | The first hut comes soonest here |

In the lab's own program these are `--graduates --settle --one-founder --habitat regions` with `--start meadow`, `maze`, `rift` or `river`. Each start has the single founder, the sparse food and the nights of [one line](Evo-reference-world#one-founder), and [its own goal](Evo-playing-end#won-or-lost). In all four the dead [lie for a minute as food](Evo-carcasses-and-growth); `--carcasses off` leaves that out. How often a family gets there is in the [findings](Evo-findings-line#one-line-in-the-large-world).

## What grows where

On endless land a family of ten can scatter until nobody has the three stones for a hearth. So here a *home* holds it together: the place where the line started, and every camp with a hearth.

- **Until the first fire** food and wood grow only around the start. A tribe founds no second camp while one of its own still lacks its hearth stones.
- **After it,** most food (seven pieces in ten) and all wood grow around a home with a living grazer nearby. The rest of the food grows near any grazer. New camps rise only near a home.
- **Stone** lies only across the river. It stays there until someone takes it, also when nobody is near.
- **A failed try at a craft** uses up its wood, but the camp keeps the stones. Elsewhere it loses both. Stone is a long walk away here, and too many families had carried it home for nothing.

The night's hunters come in around a living grazer, wherever that is.

All ground here is equally good, unless you ask for [a ground that wears](Evo-ground#places-with-a-ground-of-their-own): then the maze is poorer, the rift richer, and the river bank heals faster.

## Walls and what lies behind them

In the small maze a creature is drawn to food straight through a wall. Families died there: a grazer pressed against the wall until it starved. In the large world a creature smells nothing behind a stone wall, neither food nor wood, stone or prey. A camp, a fire or a ford it knows does not draw it either while a wall stands between. Water hides nothing.

A creature still does not plan a way around. It wanders until the way is free, which is why the first fire comes later in the maze than elsewhere.

## Reaching a place

A place is *reached* when a grazer of the line first has it in sight, which is within 6 units. The chronicle tells it once, and [the map](Evo-panels#the-map) fills in the place. For the river its whole length counts. The place where a line starts is never "reached".

Ground is *explored* where a creature or a camp has been near. That your camera passed over it, or that food fell there, does not count.

## What always holds

- **The places change only with their layout number.** A stored large world holds that number (`region_layout`), and a program that knows another layout refuses the file.
- **The explored ground is not stored.** After loading, the map shows the ground around the living and their camps, while the places that were reached stay filled.
- **The small worlds are untouched.** `--habitat maze`, `rift` and `river` in `kinetra_evo` keep their own ground and rules.
- **It grows its food in pieces.** `--ecology flow` is refused, and so are tournaments and schools, which keep to the small worlds.

The places, walls and water are in [regions.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/regions.cpp). [Why it is one world](Evo-decisions-line#one-world-instead-of-four) is with the decisions.
