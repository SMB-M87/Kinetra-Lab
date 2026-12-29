# How Evo shows a creature's brain on its own body

A creature turns away from its food, and you wonder why. The lines around it show what it senses, but not what it makes of that. So at the closest level of the zoom you also see its brain, at work on its own body: what comes in, what lights up, and what it does. This page tells how to read that picture, when it gives way to something else, and what to keep to when you draw near it.

## Table of contents

- [Reading it](#reading-it)
- [When you see it](#when-you-see-it)
- [What moves aside](#what-moves-aside)
- [At an angle](#at-an-angle)
- [In the code](#in-the-code)

[How the zoom works](Evo-window-zoom) · [Evo](Evo) · [Documentation index](Home)

## Reading it

Follow a creature to its food. At the left of its body `GOAL` lights up, some of the units in the middle answer, and at the right `FWD` glows: it walks on.

It is the same network as [BRAIN AT WORK](Evo-window#a-brain-at-work) in LAB, so there is one picture to learn. Seven groups of senses stand at the left: `GOAL`, `SPEED`, `HUNGER`, `NEAR`, `ROCK`, `HUNT` and `HEAR`. Twelve units stand in the middle, and `FWD`, `LEFT` and `CALL` at the right. Orange is positive and blue negative. A stronger value has a brighter neuron with a wider glow, and a thick line carries a strong signal.

The picture changes only when the creature decides. It shows the values of its last decision, the one it is acting on, and not what it would decide now. Nothing in it moves for show.

Senses stay left and actions right, whichever way the creature faces, so the words can be read and each neuron keeps its place. The eye at the edge of the body tells which way is forward.

With `?` on, each neuron has the card it has in the panels. The card *Its brain*, between the columns, tells what the whole picture is. The rim and the middle of the body keep the card of the creature itself.

## When you see it

The brain belongs to the same creature as [the lines of the senses](Evo-window-zoom#what-one-creature-senses), and fades in together with them, in PLAY and in LAB. It has no level of its own on the bar: the closest zoom is less than twice as close as CREATURE, so a fifth level would show the same thing.

The body must also be large enough on the screen. The brain begins to show from a radius of 28 pixels and is whole from 44; its words come at 64. A child therefore shows its brain only when you zoom in further. Words that would overlap, as on a phone on its side at an angle, wait until you come closer.

In debug mode it stays away while ENERGY or the velocity is drawn. Those marks lie on the body too, and you asked for them.

## What moves aside

A body is a busy place, and no neuron may be covered:

- **[The plate](Evo-window-zoom#who-it-is)** with the name stands above the body, beside its load, its spark or a panel that is in the way. Without room above, as on a phone on its side, it takes the nearest place in the window that is clear of the brain too. Only when there is none does it cover the body, because under a panel you could not read it at all.
- **The word of a line**, such as NEIGHBOR, slides outward along its line until it is clear of all this, the plate included. One that would leave the window goes to the nearest free place below the top row, and `CALL OF` with a long name becomes `CALL`.
- **The spark** of a creature that knows fire floats beside the body.
- **Its load** lies beyond the network at an angle. From above it already does.

Their cards and clicks move with them.

## At an angle

In 2.5D and 3D the brain lies on top of the body, as flat as that top looks, while its words stay upright.

What stands in front hides it. As a building, a rock or another creature covers more of the body, the brain fades, and it is gone once a third is covered. So a passer-by at the edge does not switch it off. Smoke does not count.

## In the code

- **The place** comes from `brain_place()` in [picking.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/picking.h). It answers which creature, where on the screen, how strongly, and how far the load and the spark move aside. Drawing, cards and clicks all use that one answer. It gives nothing when there is no brain to show.
- **The strength** by zoom and by size is `brain_share()` in [zoom_levels.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/zoom_levels.h).
- **The values** are those of `brain_now()` in [inspection.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/inspection.h). It reads the stored decision and needs no window.
- **The picture and its cards** are in [brain_in_place.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/brain_in_place.cpp). The lines, the words of the actions and the cards of the neurons are shared with the panels through [brain_graph.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/brain_graph.h).

Whatever you add beside a creature up close shares the room with the plate and the words of the lines. Keep it clear of `BrainPlace::box()`, the part of the screen the brain takes, and of the box of `creature_plate()`. Give that function the hand controls, or it avoids the panels of a desktop on a phone. Leave the middle of the body free as well: that is where the pointer finds the creature's own card.
