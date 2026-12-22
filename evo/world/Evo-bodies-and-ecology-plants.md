# A star, plants and grazers: where Evo's food comes from

In most worlds of Evo food appears out of nothing. Here it does not. A star gives light, plants turn light into growth, grazers eat their fruit, hunters eat grazers, and what dies feeds the soil. Nothing is created or lost on the way, so you can follow where every bit of energy went.

## Table of contents

- [Where food comes from](#where-food-comes-from)
- [A day under the star](#a-day-under-the-star)
- [How a plant grows](#how-a-plant-grows)
- [What a creature takes and gives back](#what-a-creature-takes-and-gives-back)
- [In a settlement](#in-a-settlement)
- [In the open world](#in-the-open-world)
- [Books that balance](#books-that-balance)

[Bodies and genes](Evo-bodies-and-ecology) · [Evo](Evo) · [Documentation index](Home)

## Where food comes from

```mermaid
flowchart LR
    Star -->|light| Plants
    Soil -->|grains| Plants
    Plants -->|fruit| Grazers
    Grazers -->|caught: a quarter| Hunters
    Plants --> Litter
    Grazers -->|dead bodies| Litter
    Hunters -->|dead bodies| Litter
    Litter -->|grains| Soil
    Litter -->|energy| Heat
```

*Takeaway:* energy passes through once, from the star to heat; the grains of the soil go round and round.

You ask for this world with `--ecology flow`. The default is `--ecology pieces`, where food appears at free points. At the default settings both feed about as many creatures: the plants of a meadow bear about 13 units of fruit per second, averaged over a day, against the 14 that appear otherwise.

The food itself is the same in both. A fruit is an ordinary piece of food, so a creature smells and eats it as always, and no brain has to learn anything new.

Plants stay an option because they change the story. Few creatures keep the knowledge of fire in such a world, and hunters catch far less ([findings](Evo-findings)).

## A day under the star

A day lasts 240 seconds: light rises and falls during the first half, and the second half is dark. The temperature follows an eighth of a day later, between 6 degrees above and 6 below the average. Warmth speeds everything up, about twice as fast for each 10 degrees, as in real chemistry.

This is another clock than [night and day](Evo-habitats-night#night-and-day) with its hunters, and the two cannot be combined.

## How a plant grows

The ground is a grid of cells, 2 units wide. Each holds plants, dead material (*litter*) and *grains* of nutrient in the soil. Once a second each cell goes through the same steps:

1. The litter decays: its energy becomes heat, its grains return to the soil.
2. The plants grow. They grow fastest at half their capacity, and only as fast as the scarcer of light and nutrients allows. They burn a little of what they have, and a little dies.
3. If there is room, the cell may bear a piece of fruit. The more plants, the likelier. A cell holds at most one.
4. A sixteenth of the plants spreads to the neighboring cells.

Rock slowly gives new grains to the soil, and a bare cell loses 2% of its soil per second to erosion. So ground that has been eaten bare gets poorer. Cells under rocks and walls grow nothing. The cells are not all updated in the same tick: each tick takes one sixtieth of them, which spreads the work evenly over the second.

The constants are in `FlowSettings` in [ecology.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ecology.h). The grid and the exact spreading are Kinetra's, `CellGrid` and `spread()`.

## What a creature takes and gives back

A creature that eats a fruit takes its energy and keeps as many grains as its body can hold. The rest falls back as dung. Having a child costs grains as well as energy, so a parent waits until it has both.

A hunter gets a quarter of what its prey still held. The remaining three quarters go into the litter where the grazer died, and so does everything a creature holds when it starves or dies of age. The ground comes back greener where many died.

Food scattered by your hand, and the bodies of newcomers, come from outside and are booked as such.

## In a settlement

[Settling](Evo-settling) works under a star too, with a few differences:

- **Sowing** puts the grazer's energy into the plants of the field. A field with seeds grows twice as fast, and four times with a running engine.
- **A smoking kiln** stops fruit around it, takes grains from the soil and slowly kills the plants there. The ground around a busy camp turns pale.
- **Mining** turns its effort into heat.

Food in patches does not go together with plants and is refused.

## In the open world

The open world would be too large to keep growing everywhere. Each of its squares therefore *sleeps* while no creature sees into it. Its fruit goes back into its plants, nothing changes, and it wakes as it stood. Together the awake squares bear at most 19 pieces per second. Plants spread within a square, not across its border.

## Books that balance

Every movement of energy and grains is written down where it happens, in the `Ledger`. At any tick the books must balance: what came in from the star and from outside equals what is held in plants, fruit, litter and creatures, plus what became heat. Grains, and all energy outside creatures, are counted in whole numbers and match exactly. The energy inside creatures is a fraction, and matches to within a billionth of what flowed through them.

That makes the efficiency of each level a measurement instead of a setting. How much of the light do grazers take in, and how much of that reaches the hunters? No rule aims at an answer; the [flows panel](Evo-panels#the-flows-panel) of debug mode shows it for the last minute, and [observed runs](Evo-reference-observed) write it to a file. `flows_between()` computes it from two ledgers.

If you add a count to the ledger or a value to the plants, see [Changing Evo](Evo-changing#a-new-member-of-the-world).
