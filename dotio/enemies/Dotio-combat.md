# Combat and difficulty in Dotio

You have two reserves: health, which keeps you alive, and mana, which you shoot with. Enemies take the first, shooting costs the second, and killing gives some of both back. This page gives the numbers, what the four difficulties change, and how the game decides that it is time for a new enemy.

## Table of contents

- [What a hit costs and earns](#what-a-hit-costs-and-earns)
- [The four difficulties](#the-four-difficulties)
- [Where new enemies come from](#where-new-enemies-come-from)

[Dotio](Dotio) · [Documentation index](Home)

## What a hit costs and earns

Both bars run from 0 to 100.

| What happens | Health | Mana |
| --- | --- | --- |
| Each second, by itself | +0.6 | +6 |
| You shoot | | −10 |
| An arrow hits you | −10 | |
| A kamikaze reaches you | −30 | |
| The hunter touches you, at most once a second | −20 | |
| You shoot an enemy dead | +10 | |
| You shoot a recovering enemy dead | +40 | +40 |
| You shoot a kamikaze dead | +20 | +20 |
| You walk into an enemy | | +20 |
| You walk into a recovering enemy | +40 | +40 |

[Gifts](Dotio-gifts#what-a-gift-gives) that lie in the maze or that a fallen enemy leaves fill the bars as well.

Two things follow from this table.

**Holding the fire button empties you.** You can shoot three times a second, which costs 30 mana, while only 6 comes back. A full bar is gone in a few seconds. After that you shoot about twice in three seconds.

**The best target is the one that is running away.** An enemy that is reloading gives four times as much as one that is shooting at you. Touching it is as good as shooting it, and free: walk into any enemy except a kamikaze or [the hunter](Dotio-hunter) and it is gone. But a catch is not a kill. It does not make your shots faster, and it does not count on the end screen.

Your shots start slow and get faster with every kill, until after a hundred kills they fly more than twice as fast. A shot stops at the first thing it meets: a wall, a crate or an enemy.

An enemy has nine or ten arrows before it must reload. It shoots at most once per second at MEDIUM. The rules are in [player.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/player.h), [weapon.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/weapon.h) and [projectiles.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/entities/projectiles.cpp).

## The four difficulties

The difficulty changes the enemies, and [how often one leaves a gift](Dotio-gifts#where-gifts-come-from). You, your shots and the maze are the same on all four. How many enemies are elite and when a hunter comes has [a table of its own](Dotio-hunter#when-they-come).

| | EASY | MEDIUM | HARD | LEGENDARY |
| --- | --- | --- | --- | --- |
| Hits to kill an ordinary enemy | 1 | 2 | 3 | 4 |
| Enemies near you at most | 8 | 12 | 18 | 24 |
| How fast new ones appear | 1 | 1.5 | 2 | 2.5 |
| How much a crowd holds back new ones | 1 | 0.7 | 0.5 | 0.4 |
| Room between a new enemy and the others, in cells | 3.5 | 3.25 | 2.75 | 2.5 |
| How hard an enemy pushes itself forward | 0.85 | 1 | 1.1 | 1.2 |
| Seconds between two arrows | 1.35 | 1 | 0.8 | 0.65 |
| Arrow speed, in cells per second | 6.6 | 7.8 | 9 | 10.2 |
| How far it aims ahead of you | 0.45 | 0.8 | 1 | 1 |
| Tries before it gives up the chase | 6 | 10 | 16 | 22 |

"How far it aims ahead" is worth knowing. At 1 the arrow flies to exactly where you will be if you walk on like this, so on HARD and LEGENDARY you only dodge it by turning. On EASY it lags behind, and walking on is often enough.

Walking speed matters just as much. Up to HARD you are faster than an enemy that chases you. On LEGENDARY you are not, by a small margin: running away in a straight line no longer works.

The numbers stand in [difficulty.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/difficulty.h). A round starts with its own copy of them, and the debug menu changes that copy while you play. Such a round no longer [counts](Dotio-rounds#which-rounds-count).

## Where new enemies come from

Enemies do not come in waves. The game keeps looking at how busy it is around you, and lets a new enemy in when it is quiet.

It counts the enemies near you, but not all equally. One within five cells counts fully; from there it counts less and less, and beyond twelve cells not at all. With one enemy or fewer around you, new ones come at full rate: one per second on EASY. With about three, a quarter of that. With five, none. On a higher difficulty the same crowd weighs less, so more is needed before the stream dries up. On top of that comes the hard limit in the table.

The game never saves up. If no enemy was allowed in for a while, there is no sudden rush afterwards; at most one appears at a time.

In 2D a new enemy never appears in view. It starts on a free cell outside what the 2D window shows, not too near another enemy. The tilted [views](Shared-views) show more floor than that, so there you can see one arrive: it grows from a dot to its full size in 0.4 seconds, or stands there at once in calm mode. Keeping it out of sight there too would give another round in each view. In the first minutes that is never far past the edge. Over five minutes the area grows until it covers everything the game computes, so later in a round they may also start far away. Pausing stops this clock and dying sets it back.

How far from you enemies are still computed, and when they are thrown away, is part of [the endless maze](Dotio-maze#what-is-awake-around-you).
