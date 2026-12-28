# How Evo's zoom goes from the whole world to one creature

Where do the four tribes live, and what does this one creature feel at this moment? Both questions are about the same world, but no single picture answers both: from far away a creature is a dot, and up close a tribe does not fit in the window. So Evo shows different things at different distances, and lets one turn into the other while you zoom. This page tells what you see where, how the bar at the right takes you there, and what to keep to when you draw something new.

## Table of contents

- [Three distances](#three-distances)
- [The bar](#the-bar)
- [Whose land it is](#whose-land-it-is)
- [What one creature senses](#what-one-creature-senses)
- [Looking from afar explores nothing](#looking-from-afar-explores-nothing)
- [In the code](#in-the-code)

[Reading the world](Evo-window) · [Evo](Evo) · [Documentation index](Home)

## Three distances

| Level | What you see |
| --- | --- |
| WORLD | The land of each tribe in its color, with its name. A camp is a warm glow while its fire burns and a small dot while it does not |
| CAMP | The creatures and everything around them, as [Reading the world](Evo-window) describes |
| CREATURE | One creature that fills much of the window, with lines to what it senses |

There is no hard step between them. As you zoom out, the creatures fade while the land of their tribe comes up, so one of the two is always in view. What belongs to a creature fades with it: its trail, its load, and in LAB its circles and lines. The ring around the creature you chose and the names stay, so that you can still find it. A click hits only what is drawn: from afar that is a camp, as wide as its light, and no longer a creature.

The fades happen at fixed zooms, counted in pixels per unit of the world, and not at a share of the window. A creature of three pixels is unreadable on a large screen too.

All this needs land without an edge, which every card of the launcher has. In a walled habitat, such as the small meadow of `kinetra_evo`, the whole world is already in view. There you get only the lines up close, and no bar.

## The bar

The bar at the right edge names the three levels, and the lit one is where you are. Tap a level to glide there:

- **WORLD** goes out until all explored land fits in the window.
- **CAMP** goes to the camp nearest to the middle of the view. Without a camp it goes to the nearest creature.
- **CREATURE** goes to the creature you chose, else to the nearest, and follows it.

WORLD and CAMP let the camera go but keep your creature chosen, so CREATURE leads back to the same one. A glide takes from half a second to about two seconds, longer the farther it goes, and is skipped in calm mode. Zoom, drag or choose something on the way and the glide ends at once: the camera is yours.

By touch the bar starts low, near your thumb, because in the middle it covered the land on a phone. It moves aside for open panels, and is left out when no free place remains. The menu of [your hand](Evo-hand) opens beside it; where there is no room for both, the bar is gone until the menu closes.

## Whose land it is

Every camp and every grazer counts for its tribe on the ground around it, a camp more strongly and farther than a grazer. The tribe that counts most holds the spot, and where nobody counts enough the ground is nobody's. Between two equal tribes the border therefore lies halfway. A camp holds its land also while its tribe is away.

This is the land of *this moment*. The overlay [TERRITORY](Evo-playing#settings-and-debug-mode) of debug mode answers another question: where grazers stood in the last minute. That memory is empty just after a start, and it has no outline.

## What one creature senses

Up close, lines run from one creature: the one you follow if it is in view, else the one nearest to the middle. Each of its eight directions has a line to the nearest thing it feels there, with a word at it: green for a NEIGHBOR, gray for a ROCK, red for a HUNTER. A dim line without a word means that it feels nothing that way. One more line goes to its GOAL.

The lines are read from the same inputs that its brain gets, so the picture never shows more than the creature knows. What it hears is not among them; the [brain panel](Evo-window#a-brain-at-work) shows that.

## Looking from afar explores nothing

On endless land the camera is not innocent. Land appears where it looks, and plants begin to grow there. If WORLD did the same, one tap would change the world.

So the camera lays out no land during a glide, nor at any zoom where the creatures are gone. A little closer than that it does so only for the middle of its view, as much as a view of twice the start area holds. At CAMP and CREATURE it lays out what you see. Whoever adds another way to look has to decide this again.

## In the code

- **The levels** are in [zoom_levels.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/zoom_levels.h): the list `zoom_levels`, the zooms at which things fade, and `zoom_shares()`, which says how strongly the land, the creatures and the lines are drawn. `sense_rays()` gives the lines of one creature.
- **The land** comes from `territories()` in [territories.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/territories.h), which only reads the world. Its grid follows the tribes and not the camera, or the borders would shimmer while you move. The `Application` renews it at most ten times a second, and only while it is visible.
- **The camera** glides in `Application::glide_to()` and `glide()`. `Application::zoom_limits()` holds how far and how close you can go.
- **The bar** is [zoom_bar.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/zoom_bar.cpp). It takes its place from what `panel_places()` leaves free, so a new panel belongs in that list.

Something new that you draw for each creature must fade with `creatures_shown()` and the creatures' share, in [world_drawing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/world_drawing.cpp) and in its explain card. Otherwise it hangs over the land without its creature. A thing that fades has a card only from a quarter of its strength on (`explained_share`), so that something almost invisible does not take the pointer from what lies below it.
