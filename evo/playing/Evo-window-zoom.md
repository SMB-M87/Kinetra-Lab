# How Evo's zoom goes from the whole world to one creature

Where do the four tribes live, and what does this one creature feel at this moment? Both questions are about the same world, but no single picture answers both: from far away a creature is a dot, and up close a tribe does not fit in the window. So Evo shows different things at different distances, and lets one turn into the other while you zoom. This page tells what you see where, how the bar at the right takes you there, and what to keep to when you draw something new.

## Table of contents

- [Four distances](#four-distances)
- [The bar](#the-bar)
- [Whose land it is](#whose-land-it-is)
- [Who it is](#who-it-is)
- [What one creature senses](#what-one-creature-senses)
- [Looking from afar explores nothing](#looking-from-afar-explores-nothing)
- [In the code](#in-the-code)

[Reading the world](Evo-window) · [Evo](Evo) · [Documentation index](Home)

Subpage: [A creature's brain on its own body](Evo-window-zoom-brain)

## Four distances

| Level | What you see |
| --- | --- |
| WORLD | The land of each tribe in its color, with its name. A camp is a warm glow while its fire burns and a small dot while it does not |
| REGION | Several camps with everybody who lives there. Each creature is a dot in the color of its tribe's land, a hunter a red one. A camp has a ring in its tribe's color and the same light as from afar; a field is a brown disc with green rows, a mine a gray hill with a dark mouth |
| CAMP | The creatures and everything around them, as [Reading the world](Evo-window) describes |
| CREATURE | One creature that fills much of the window, with [a plate that says who it is](#who-it-is), lines to what it senses and [its brain at work](Evo-window-zoom-brain) on its body |

There is no hard step between them. As you zoom in, the land of a tribe breaks up into the dots of its creatures, and each dot turns into a body. So something always shows where the tribe is. What a creature carries or leaves behind fades with its body: its load, its trail, the ring of its call. The circles and lines of LAB stay as long as the dots do. The ring around the creature you chose stays at every distance, so that you can still find it. So do the names, except up close, where the plate takes over the name of its creature.

A click hits only what is drawn. From afar that is a camp, as wide as its light. In a region it is a dot, also one that lies over a camp, and a body counts only once you can see it.

The fades happen at fixed zooms, counted in pixels per unit of the world, and not at a share of the window. A creature of three pixels is unreadable on a large screen too. For the same reason a dot, a light and the sign of a field or a mine keep one size on the screen. A dot gives way when the body has outgrown it, so larger creatures show their bodies from farther away.

A narrow window shows less of the world at the same zoom. That is why an upright phone opens the open world among the dots, while a desktop opens it among the bodies.

All this needs land without an edge, which every card of the launcher has. In a walled habitat, such as the small meadow of `kinetra_evo`, the whole world is already in view. There you get only the plate, the lines and the brain up close, and no bar.

## The bar

The bar at the right edge names the four levels, and the lit one is where you are. Tap a level to glide there:

- **WORLD** goes out until all explored land fits in the window.
- **REGION** goes to the camp nearest to the middle of the view, and stays far enough away to show its neighbors.
- **CAMP** goes to that same nearest camp, close by. Without a camp both go to the nearest creature.
- **CREATURE** goes to the creature you chose, else to the nearest, and follows it.

WORLD, REGION and CAMP let the camera go but keep your creature chosen, so CREATURE leads back to the same one. A glide takes from half a second to about two seconds, longer the farther it goes, and is skipped in calm mode. Zoom, drag or choose something on the way and the glide ends at once: the camera is yours.

By touch the bar starts low, near your thumb, because in the middle it covered the land on a phone. It moves aside for open panels, and is left out when no free place remains. The menu of [your hand](Evo-hand) opens beside it; where there is no room for both, the bar is gone until the menu closes.

## Whose land it is

Every camp and every grazer counts for its tribe on the ground around it, a camp more strongly and farther than a grazer. The tribe that counts most holds the spot, and where nobody counts enough the ground is nobody's. Between two equal tribes the border therefore lies halfway. A camp holds its land also while its tribe is away.

This is the land of *this moment*. The overlay [TERRITORY](Evo-playing#settings-and-debug-mode) of debug mode answers another question: where grazers stood in the last minute. That memory is empty just after a start, and it has no outline.

## Who it is

Up close everything is about one creature: the one you follow if it is in view, else the one nearest to the middle. A plate gives its name, or its kind and number, such as `GRAZER 1238`. **ENERGY** is a share of the most its body can hold, and turns red under a quarter. **AGE** counts the seconds it has lived; its bar is full at the end of this body's own lifetime, which is longer for a large one.

A click on the plate takes its creature. [What moves aside](Evo-window-zoom-brain#what-moves-aside) tells where the plate goes when the room above the body is taken.

## What one creature senses

Lines run from that same creature. Each of its eight directions has a line to the nearest thing it feels there, with a word at it: green for a NEIGHBOR, gray for a ROCK, red for a HUNTER. A dim line without a word means that it feels nothing that way. One more line goes to its GOAL.

The lines are read from the same inputs that its brain gets, so the picture never shows more than the creature feels.

A [call](Evo-habitats-night#calls) it hears is a dashed line to the caller, stronger as the call sounds louder, with a word such as `CALL OF GRAZER 1119`. Calls reach farther than the other senses, so the caller is mostly outside the window. It is the call of its last decision, the one that lights up `HEAR` in [the brain on its body](Evo-window-zoom-brain).

## Looking from afar explores nothing

On endless land the camera is not innocent. Land appears where it looks, and plants begin to grow there. If WORLD did the same, one tap would change the world.

So the camera lays out no land during a glide, nor at any zoom where the creatures are gone, dots included. A little closer than that it does so only for the middle of its view, as much as a view of twice the start area holds. At CAMP and CREATURE it lays out what you see. Whoever adds another way to look has to decide this again.

## In the code

- **The levels** are in [zoom_levels.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/zoom_levels.h): the list `zoom_levels`, the zooms at which things fade, and `zoom_shares()`, which says how strongly the land, the creatures and the lines are drawn. `creature_shares()` divides the creatures' share between dot and body. `sense_rays()` gives the lines of one creature, except that of a call.
- **The plate** is [creature_plate.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/creature_plate.cpp). Its numbers and the call come from `creature_details()` in [inspection.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/inspection.h). Whatever draws a name in the world asks `loose_names()` how much of it is left, or the name stands there twice.
- **The land** comes from `territories()` in [territories.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/territories.h), which only reads the world. Its grid follows the tribes and not the camera, or the borders would shimmer while you move. The `Application` renews it at most ten times a second, and only while it is visible.
- **The camera** glides in `Application::glide_to()` and `glide()`. `Application::zoom_limits()` holds how far and how close you can go.
- **The bar** is [zoom_bar.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/zoom_bar.cpp). It takes its place from what `panel_places()` leaves free, so a new panel belongs in that list.

Something new that you draw for each creature must fade in [world_drawing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/world_drawing.cpp), or it hangs over the land without its creature. First decide what it belongs to. A part of the body fades with the body's share, and its explain card asks `bodies_shown()`. What still means something around a dot, such as a line between two creatures, fades with the creatures' share.

A thing that fades has a card, and takes a click, only from a quarter of its strength on (`explained_share`), so that something almost invisible does not take the pointer from what lies below it. What has a fixed size in pixels, such as a dot (`dot_pixels`) or a camp's sign (`camp_sign_pixels`), must have its card, and a dot also its click, at the size it is drawn.
