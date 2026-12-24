# Gifts, cages and allies in Dotio's maze

Mana comes back slowly and health hardly at all, so sooner or later you need more than waiting gives. The maze holds it: gifts at the ends of corridors, crates that break open, and cages with a creature inside that will fight for you. This page tells where to look, what you get, and why the maze of a seed stays the same with all of this in it.

## Table of contents

- [What a gift gives](#what-a-gift-gives)
- [Where gifts come from](#where-gifts-come-from)
- [A cage and its ally](#a-cage-and-its-ally)
- [What stays the same](#what-stays-the-same)
- [Invariants and contracts](#invariants-and-contracts)

[Dotio](Dotio) · [Documentation index](Home)

## What a gift gives

Walk over a gift and you have it. A blue one gives 30 mana, a red one 25 health, and a text such as `+30 MANA` stands above the place for a second. Take several at once and the text adds them up.

If that bar is already full, the gift stays where it is. You can remember the place and come back when you are hurt.

A **large gift** counts double: 60 mana or 50 health. Only [an elite or the hunter](Dotio-hunter) leaves one.

Some gifts wait for you and others do not. One in a dead end lies there all round. One that was dropped is gone after 15 seconds, and the ring around it runs out like a clock to show how much is left.

## Where gifts come from

| Source | What you find | How long |
| --- | --- | --- |
| A dead end of the maze | Mana in four of nine, health in two of nine, a cage in the other three | All round |
| An enemy you shoot dead | A gift in 30% of the kills on EASY and 25% on the others; one in three is health | 15 seconds |
| A cracked crate | The gift its mark shows: a diamond is mana, a cross is health | 15 seconds |
| Emergency aid | One mana gift, four to six cells away on foot | 15 seconds |
| Your ally | Now and then mana or health | 15 seconds |

**A cracked crate** is one of every three [crates](Dotio-maze#crates). Your first shot pushes it, as it does any crate; the second breaks it. Arrows and your ally's shots only push it.

**Emergency aid** is for whoever keeps firing on an empty bar. If your mana stays under 10 for eight seconds, a gift appears a short walk away, at most once in 45 seconds. The distance is measured along the corridors, not through a wall, because a place four cells away can be a long walk.

## A cage and its ally

A dead end without a gift holds a round gray cage with a creature in it. Walk up to it, and the creature is your ally until it falls.

```mermaid
stateDiagram-v2
    [*] --> Held
    Held --> Follow: you touch the cage
    Follow --> Fight: sees an enemy
    Fight --> Follow: sees none
    Follow --> Fall: tenth arrow
    Fight --> Fall: tenth arrow
    Fall --> [*]
```

*Takeaway:* an ally keeps following you while it fights, and only arrows can bring it down.

It shoots at the nearest enemy it sees within eight cells, once in three seconds, and each hit counts for one. It does not aim ahead, so it misses whoever runs. Its kills are yours on the end screen and for the speed of your shots, but they give no health and no mana back: that reward is for your own aim. So let it start on an enemy and finish the work yourself.

An arrow that meets the ally first is stopped there, and costs it one of its ten hits. Enemies never aim at it, and touching one does nothing to either. Keep it between you and them.

It walks a little faster than you and goes through crates. If you still get more than twelve cells away, or it finds no route, it stands beside you again. You cannot lose it.

You have one ally at a time. Touch another cage meanwhile and it says `ONE ALLY AT A TIME`. After `ALLY DOWN` the next cage opens. On the [map](Dotio-map) you see your ally, but no cages: finding those is the game.

## What stays the same

What lies in a dead end and which crates are cracked follow from the seed and the cell, like the walls. So the same maze always has the same gifts in the same places, whichever way you came. The rest is drawn while you play, from [rows of chance of its own](Dotio-ticks#chance-that-repeats-itself), and changes nothing in the maze or in where enemies appear.

What you took does not come back. A taken gift, an opened cage and a broken crate stay away until the next round, also when you walk far off and return. Otherwise walking to and fro would make gifts out of nothing. In a new round of the same maze everything is there again.

## Invariants and contracts

The types are in [entities/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio/include/dotio/entities).

- **`dead_end_at()`** answers for any cell of the whole maze, loaded or not: no dead end, one with its gift, or one without. A dead end without a gift is where `Cages` puts a cage, so there is no second draw.
- **`Pickups`** owns the gifts that lie there and the list of taken ones. That list is in places of the whole maze, which do not shift along with the player.
- **`Crates::strike`** is the only way to break a crate. It returns what lay inside, and the `Simulation` drops it.
- **`Ally`** keeps a pointer to its world. Whoever copies a world has to call `join` on the copy, as for the enemies; otherwise the ally in the copy acts in the original.
- **The gifts are taken** in one step of the update, after the crates move and before anything flies. Health you pick up therefore counts against an arrow in the same update.
