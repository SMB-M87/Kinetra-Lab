# Evo's roads and stores

A grazer that carries wood home leaves no mark on the land, and a camp with a full pile stops gathering. Two options change that. With roads, the ways that loads take wear into paths on which everyone walks faster. With stores, a camp can keep four times as much, and carts bring some of it to camps that have little. Both are off in every world until you ask for them.

## Table of contents

- [Asking for them](#asking-for-them)
- [How a road appears](#how-a-road-appears)
- [Who follows it, and who is faster](#who-follows-it-and-who-is-faster)
- [A store](#a-store)
- [A cart that hauls](#a-cart-that-hauls)
- [From wear to a picture](#from-wear-to-a-picture)
- [What always holds](#what-always-holds)

[How Evo's creatures build a village](Evo-settling) · [Evo](Evo) · [Documentation index](Home)

## Asking for them

```sh
kinetra_evo --settle --seed 11 --roads on --stores on
kinetra_evo --graduates --settle --one-founder --habitat regions --seed 102 --roads on --stores on
```

The first is a meadow whose camps are joined by roads within half an hour. The second is the large world, where roads are rarer. The options work apart or together.

**No launcher card uses them, and the lab's own program has them off too.** They [did no measurable harm and no proven good](Evo-findings-roads), and drawing roads costs time. Whether they should be on because they are nice to see [is not decided](Evo-open#roads-and-stores).

`--roads watch` is for measuring: loads wear the ground, but nobody follows or feels it, and the window draws nothing. `--stores on` needs a world with camps, so it goes with `--settle`.

## How a road appears

Take a grazer with two pieces of wood on its way to its camp. The land is divided into squares of 2 units, and every square it crosses gets one *crossing* of wear. When a second load comes over the same square, that square is road. A grazer that pulls a cart counts for three, so one cart makes a road at once.

Only the way home with a load counts. A grazer that looks for wood, walks with empty hands or stands still wears nothing. Neither does anyone within 4 units of a camp, where all ways meet.

Wear fades. It halves every 900 seconds, so a square that was crossed four times and is then left alone stops being road after a quarter of an hour. Only worn squares are kept in memory, so untouched land costs nothing.

A road wears no soil, and [worn soil](Evo-ground) is no road. The two options have nothing to do with each other.

## Who follows it, and who is faster

Loads come from random places. If each walked straight home, the wear would lie everywhere and join into nothing. So a grazer with a load looks for worn ground:

```mermaid
flowchart TD
    Load["Carries a load to a camp"] --> Near{"Within 4 units of it?"}
    Near -->|yes| Straight["Walks straight in"]
    Near -->|no| Look["Looks 4 units ahead,<br/>in nine directions up to 50° aside"]
    Look --> Worth{"Is a worn way worth its detour?"}
    Worth -->|no| Straight
    Worth -->|"yes, and nothing blocks it"| Bend["Steers along it"]
    Bend -->|"looks again at its next decision"| Near
```

*Takeaway:* use attracts use. A way that was taken twice draws the third load, and fading removes the ways that nobody takes.

A direction is worth its wear, counted up to four crossings, minus what the turn costs. Straight on wins a tie. Its goal stays the camp; only the point it steers at moves, and its brain does the walking as always. A load that comes [over the ford](Evo-habitats-river) keeps the way it knows: it wears the ground but bends to no road. When [a flood](Evo-hand-flood) lies in the way, wear does not count and the load takes the smallest dry turn, up to 100° aside.

**A road is faster for everyone**: another tribe, a hunter, a grazer without a load. Top speed and push are one and a half times the usual, for no more energy per unit walked.

## A store

A camp's pile holds twelve pieces of wood. A *store* holds 48, and 24 stones. A grazer that knows [building](Evo-settling-crafts#huts) raises one with a delivery, for four pieces of wood, when three things are true: the camp has two huts, its fire burns, and half a pile is left for the fire. The store takes the place of the third hut, which is not built in a world with stores. It is no craft of its own and no step of the ladder.

**Every camp gets its ordinary pile first.** Only when no camp of the tribe wants anything do its grazers gather more, for the store. A load on its way home goes to a camp in want before a nearer store. Without that rule the nearest store takes every load and the other camps go without.

## A cart that hauls

When a grazer with a cart stands at a store, it may take a load to another camp. So may one with empty hands that knows the wheel, if a cart waits there. It takes wood if it can, else stone, and three to six pieces at a time.

- **What the store can spare** is the wood beyond half an ordinary pile, or the stones beyond those the camp wants itself.
- **Where it goes** is the camp of its tribe that has the least. That camp must lie within 48 units and not behind a wall, and hold less than half of what the store holds. Loads already under way there count as delivered.
- **If that camp is full or gone** when the cart arrives, it goes to the nearest other camp with room. Only when there is none does it bring the load back.

A hauler picks nothing up on its way and founds no camp. Its cart stays at the camp that got the load. Because a haul is a load on its way to a camp, it wears a road too, three times as fast as a grazer on foot.

## From wear to a picture

[What you see](Evo-window#roads-and-stores) is not the squares themselves. Once a simulated second, `RoadLines` in [overlays.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/overlays.h) turns them into lines:

1. **It picks the squares that stand out**, worn at least 1.1 times as much as the 5 by 5 squares around them. In a meadow nearly all ground is road; with one fixed threshold it would become a single slab. A square that was picked stays until it falls below 0.95, so lines do not flicker.
2. **Kinetra finds the lines** through those squares, with its [ridge lines](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-ridge-lines).
3. **Each point gets the wear of the ground under it.** From two crossings it is drawn as road, from half a crossing as a dotted trace.
4. **Each piece fades** in and out over two seconds, and slides when it has moved less than a unit. So a road that shifts does not jump.

Colors, widths and dashes stand together in [road_look.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/road_look.h).

## What always holds

- **Off changes nothing**, and `watch` changes nothing but the count of the wear.
- **Neither draws a random number.** A world with them differs only by what creatures do differently.
- **Material adds up.** Every piece that is gathered is carried, stored, built with or burned, also when a hauler dies on its way and drops its load.
- **A stored world keeps both**, a haul in progress included ([versions](Evo-reference-files-versions#ground-carcasses-roads-and-stores)). It can gain roads or stores, but not lose or change them.
- **`--ecology flow` is refused**, because its files have no place for them.
- **Ask `World::goal_of()` where a creature is going.** `attractor_of()` gives the point it steers at, which on a road lies aside.

The rules are in [roads.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/roads.cpp) and [stores.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/stores.cpp). `Roads` knows nothing of the world: camps and walls come in as arguments. The numbers are the fields of `RoadSettings` and `StoreSettings`. They have no options, but in a stored world you can change them on its line `layers`. Why they are as they are is with the [decisions](Evo-decisions-settling-roads).
