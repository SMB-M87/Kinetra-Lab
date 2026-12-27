# Evo's habitats: meadow, maze, gate and river

A habitat is the kind of place a world of Evo is: an open meadow, a maze, a land behind a gate, a map without an edge, or a meadow cut in two by a river. The creatures and their rules are the same everywhere. What differs is what the place asks of them, and so what evolution makes of them.

## Table of contents

- [Habitats](#habitats)
- [The maze](#the-maze)
- [The rift and its stone tools](#the-rift-and-its-stone-tools)
- [The open world](#the-open-world)
- [The river](#the-river)
- [All of them in one world](#all-of-them-in-one-world)
- [Food in patches](#food-in-patches)
- [What lives there](#what-lives-there)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

Subpages: [Hunters, night and calls](Evo-habitats-night) · [The river](Evo-habitats-river) · [The large world](Evo-habitats-regions)

## Habitats

| Habitat | What it asks | Option |
| --- | --- | --- |
| Meadow | Find food among a few rocks | `meadow`, the default |
| Maze | Find a way around walls | `maze` |
| Rift | Break a gate together | `rift` |
| Open world | Spread over land that keeps going | `open` |
| River | Fetch stone from across the water | `river` |
| Large world | All of these, one after the other | `regions` |

You choose one when a run starts, with `--habitat NAME` in the lab's own program. The launcher's cards all start the large world. The meadow measures 64 by 40 units; a creature is one unit wide. With the same seed and the same school every habitat begins with the same brains, but not with the same positions, because terrain decides where there is room.

Four of the six also have a *school* of their own, in which creatures evolved in that place for a while ([habitat schools](Evo-schools-and-duels#habitat-schools)). The river and the large world use the meadow's.

## The maze

The maze is a meadow with walls in alternating passages. Creatures sense walls as they sense rocks, and slide along them instead of sticking. Food and newcomers appear only on open floor. Nothing plans a route: a creature is drawn to the food it smells, even straight through a wall, and has to get around with what its brain does about nearby surfaces.

## The rift and its stone tools

In the east wall of this meadow is a purple gate. Twelve separate bumps break it. A creature that keeps leaning on it counts once, until it has backed off by its own radius, so it takes several creatures or a stubborn one. Behind the gate lies a second area with a store of food, and creatures then cross freely in both directions.

With `--tools` there is a quicker way. Fed grazers pick up loose stones, and two stones make a *wedge*. There are two amber work sites, one at the gate and one at a solid wall, and at first a grazer cannot tell which is the good one. A wedge at the gate does the damage of three bumps and is used up. At the wall nothing happens, and the grazer takes its wedge back to choose again.

With `--experience` as well, a grazer remembers how each site turned out and comes to prefer the one that worked, while it still tries the other now and then. That memory is its own: a newborn starts with empty hands and no opinion. The work ends once the gate is open. The code is in [crafting.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/crafting.cpp).

## The open world

The open world has no edge. It is made of squares, and a square appears when a creature or your camera comes near it, even while the game is paused. The map shows only the ones a creature or a camp has been near. Each square follows from the world's seed and its place on the map, so coming back shows the same rocks and the same ground, and a stored world has to remember only which squares were seen.

Food and building material appear near the population. Once the food is at its limit, a piece that lies more than two squares from every creature is moved to where creatures are. A piece you scattered by hand is never moved.

`--open-world` opens one particular open world, which was stored after ten simulated minutes and goes on from there ([the world of the release](Evo-schools-and-duels-world)).

## The river

A river divides the meadow. All wood lies on one bank and all stone on the other, and there are two places to wade across, a narrow one and a wide one. A tribe can light its first fire with the stones it finds at home, but every hut needs a crossing. [The river](Evo-habitats-river) explains the map and how a tribe learns the way.

## All of them in one world

The large world puts a meadow, a maze, a rift and a river on one endless land. A family starts at one of them and finds the others as it spreads. Some rules differ there: a wall stops smell, and food grows near home. [The large world](Evo-habitats-regions) explains what lies where, and why.

## Food in patches

With `--patches` food no longer grows everywhere, but in three round patches of 3 units radius. A patch that has grown 160 pieces, which takes about half a minute, *wilts*: what lies there stays until it is eaten, and the patch starts again at a random free place. The three start a third of a life apart, so one wilts roughly every eleven seconds. The total amount of food stays the same.

The option also changes two senses. Creatures smell food, and hunters smell prey, only as far as they see, 6 units instead of 18. They hear calls over 40 units instead of 12. A creature that has lost its patch therefore hears others long before it smells food. That makes a world in which a call could carry news, which is why the option exists.

Patches work in every habitat. They feed more creatures with the same food, but the population crashes now and then. A change of the patch rules (`with_patches()` in [world.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world.cpp)) changes what the option means everywhere at once, so the [measurements](Evo-findings) must then be made again.

## What lives there

Hunters, nights and calls are no part of a habitat and can be added to most of them: see [Hunters, night and calls](Evo-habitats-night). So can [settling](Evo-settling), [a ground that wears, and seasons](Evo-ground), [carcasses and growing children](Evo-carcasses-and-growth), and [roads and stores](Evo-roads-and-stores).

To add a habitat or a rule for one, see [Changing Evo](Evo-changing#a-new-habitat).
