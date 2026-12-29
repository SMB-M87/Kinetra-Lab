# What a flood does in Evo

What happens to a village when its road is cut for a minute? In [LAB](Evo-playing#two-views-play-and-lab) your hand can let water rise over a round piece of ground. Nobody can walk through it, so everybody shows you what they do when the usual way is closed. This page tells what the water does, and what to keep in mind when you change the code around it.

## Table of contents

- [Try it](#try-it)
- [What the water does](#what-the-water-does)
- [Camps under water](#camps-under-water)
- [When creatures wait](#when-creatures-wait)
- [In the code](#in-the-code)

[Helping Evo's creatures with the hand](Evo-hand) · [Playing Evo](Evo-playing) · [Documentation index](Home)

## Try it

Switch to LAB, click the ground close to a camp with a burning fire, and choose FLOOD. The ring in the world shows what the water will cover: everything within 6 units. It rises, and whoever stood there is washed to the edge. The fire is out.

A countdown at the top right gives the seconds left. After a minute of the world's time the water falls, the food that lay under it is there again, and the camp can light its fire.

One flood runs at a time. The menu of a camp has no line FLOOD, so to flood a camp you click the ground beside it.

## What the water does

Think of a rock that comes and goes. Creatures sense it as a rock and slide along its edge when they walk into it. The whole circle counts from the first moment to the last; only the picture shows it rising and falling.

- **Whoever stands in it is carried out**, at 3 units a second, along the shortest free way round rocks and walls. What the creature wants makes no difference. Nobody drowns.
- **Whoever finds no dry place**, because a crowd, a rock or a wall fills it, stays at the edge with its feet in the water and goes no deeper.
- **Nothing grows there**: no food, wood, stone or plant. What lies there stays, but nobody can smell, take or eat it.
- **Hunters still sense prey** that stands in the water. They do not go in after it, but at the edge they can catch it by touch.

## Camps under water

A camp counts as flooded when its center is under water. Its fire goes out, and with it the light that sheltered its people at night. Its stock stays. Until the water falls nobody brings anything, takes anything or lights the fire, and your WOOD, STONE and FIRE are refused with the reason, as is every tool under water except DROUGHT.

A field, kiln, mine or hut that lies under water stops as well, also when the camp itself is dry. A flooded hut shelters nobody.

Creatures choose their work accordingly. They take a dry camp, cart, piece of wood or [ford](Evo-habitats-river) instead of a flooded one, and look for food if there is none. Only a [haul](Evo-roads-and-stores#a-cart-that-hauls) under way keeps the camp it was meant for. A load that would follow a [road](Evo-roads-and-stores) through the water takes the smallest dry turn, and uses the road again afterwards.

## When creatures wait

Not everybody finds the way round at once. For food or a camp *behind* the water a creature keeps heading straight for it and slides along the edge, as at a rock. Two cases can hold one up until the water falls:

- the dry way leads into a gap between the water and the edge of the world that is too narrow for its body;
- the water just misses a ford, which then counts as dry, but leaves too little room for a large body.

Both last a minute at most, and nobody is harmed.

## In the code

The rule is in [flood.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/flood.cpp). `World::start_flood()` begins it, and the system COUNT FLOOD ends it. Switch that system [off](Launcher-overlays-debug#switching-systems-off) and the water stays. The size, the time and the pace of the current are the settings `flood_radius`, `flood_seconds` and `flood_wash`.

- **Can something stand here?** Ask `World::can_stand(point, radius)`. It is false in a rock, a wall, the shut gate or the water, and outside the world. In the open world it also knows the rocks on ground that nobody has seen, without revealing them. For one creature among others, ask [`standing_for()`](Evo-hand-move#in-the-code). `World::flooded(point, margin)` tells whether the water is the reason.
- **A new thing that a creature can head for must leave out what is flooded**, or the creature waits hungry at the edge for a minute. `home_of(creature, true)` gives the nearest dry camp and `dry_ford()` a dry ford. `camp_for()` skips flooded camps, except for a haul under way, and can find none.
- **`blocked()` counts the water as a wall**, so nobody sets out for a partner across it. A road also asks `water_between()`, about the whole way to the camp.
- **The way out is a distance field** over the circle, made of Kinetra's `WeightedGrid` and `DistanceField`. `WayOut` makes one for each class of body size when somebody first needs it. They are dropped when the water falls or when the rift opens, because then there may be a shorter way.
- **A stored world keeps a running flood** and goes on with it tick for tick ([versions](Evo-reference-files-versions#the-hand-rules-and-minds)).

Why the water is harmless and why it counts as a rock is with the [decisions](Evo-decisions-window-hand#the-strong-tools-of-lab), and what the tests hold with [the tests of the hand](Evo-tests-window-hand#the-flood).
