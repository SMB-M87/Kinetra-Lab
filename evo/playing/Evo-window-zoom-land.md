# How Evo shows whose land it is and where families move

From far away you cannot see a single creature of Evo, but you can see what the creatures do together: each tribe holds land, and now and then a family leaves for another part of it. The first is a colored area, the second an arrow. This page tells how to read both, when an arrow comes and goes, and where the code works them out.

## Table of contents

- [Whose land it is](#whose-land-it-is)
- [Where a family moved](#where-a-family-moved)
- [When an arrow comes and goes](#when-an-arrow-comes-and-goes)
- [A creature moved by hand](#a-creature-moved-by-hand)
- [In the code](#in-the-code)

[How the zoom works](Evo-window-zoom) · [Evo](Evo) · [Documentation index](Home)

## Whose land it is

Every camp and every grazer counts for its tribe on the ground around it, a camp more strongly and farther than a grazer. The tribe that counts most holds the spot, and where nobody counts enough the ground is nobody's. Between two equal tribes the border therefore lies halfway. A camp holds its land also while its tribe is away.

This is the land of *this moment*. The overlay [TERRITORY](Evo-playing#settings-and-debug-mode) of debug mode answers another question: where grazers stood in the last minute. That memory is empty just after a start, and it has no outline.

## Where a family moved

Start OPEN WORLD, tap WORLD on [the bar](Evo-window-zoom#the-bar) and let it run. After a while arrows appear over the land. Each belongs to one family: it starts where the family's ancestor stood, at most two minutes ago, and points to the middle of where its living descendants stand now. It has the color of the tribe, and is thicker for a larger family.

Hardly any grazer makes the whole journey, because few live for two minutes. The parents set out, and their children arrive. So an arrow follows a line from parent to child, and not one creature.

An arrow is part of the picture from afar. It fades together with the land as you zoom in, and lies under the lights of the camps and the names of the tribes. With `?` on it has the card *Migration*. A click on it picks nothing. Hunters have no arrows, and a walled habitat has none either.

## When an arrow comes and goes

Creatures wander all the time, and an arrow for every stroll would say nothing. A family gets one only when all of this holds:

| | To begin | To go on |
| --- | --- | --- |
| Living grazers of the family | 4 | 2 |
| Distance from the ancestor's place to the family's middle | 40 units | 28 units |
| That distance as a share of how far its members are from that place on average | 0.8 | 0.6 |

Forty units is the reach of a camp's land and a grazer's together, so the family has really left. The share tells a family that went one way from one that spread in all directions, whose middle hardly moves.

Going on asks less than beginning. With one limit for both, a family near it would make its arrow blink. An arrow fades in and out in two seconds. A family that has arrived and stays loses its arrow within two minutes, because by then its ancestor's place lies in the new land.

The window's application remembers these two minutes, and the world does not. So the record is not in a saved world: it starts empty when you open or restart one, and the first arrows need time to come.

## A creature moved by hand

A grazer that you [put down elsewhere](Evo-hand-move) did not walk there, so no arrow may say it did. Its line starts anew where you put it, and the children it has later belong to that new line. Children born before the move stay in the old one.

## In the code

- **The land** comes from `territories()` in [territories.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/territories.h), which only reads the world. Its grid follows the tribes and not the camera, or the borders would shimmer while you move. The `Application` renews it at most ten times a second, and only while it is visible.
- **The families** come from `Migrations` in [migrations.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/migrations.h), which needs no window and holds the limits above. `observe()` may be called after every step: it notes the grazers once per simulated second, and only on endless land. It never changes the world, so the same seed gives the same arrows. `carried()` must follow every move by hand, and `clear()` every new world.
- **The arrows to draw** come from `migration_arrows()` in [world_drawing.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/world_drawing.h), with the fade of the land worked in. The drawing and the card both use it. `Migrations::shown()` knows nothing of the zoom, so do not draw from it directly.
