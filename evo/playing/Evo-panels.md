# Evo's statistics and map

While you play, Evo keeps its numbers out of the way. One button brings up a sheet with a picture of your family: what its members died of, how many lived, and what they built. Debug mode adds the exact numbers. On land without an edge a small map is always at hand. This page tells what each panel shows.

## Table of contents

- [The statistics sheet](#the-statistics-sheet)
- [What debug mode adds](#what-debug-mode-adds)
- [The flows panel](#the-flows-panel)
- [The map](#the-map)
- [The name of the world](#the-name-of-the-world)
- [In the code](#in-the-code)

[Reading the world](Evo-window) · [Evo](Evo) · [Documentation index](Home)

## The statistics sheet

Press STATS in the top row. A sheet slides over the lower part of the window; the `×` or STATS closes it again. Evo always starts with it closed, and PLAY and LAB show the same one.

What does this family die of? That is the first thing you see. Every life so far is part of one bar, cut by how it ended: grey starved, blue died of old age, red was caught by a hunter, and gold is still alive. Each part carries its number. A part too small for its words has them outside the bar.

Under the bar stands how the living are doing:

- **The curve** shows how many lived, over the last ten simulated minutes at most. It is drawn against its own peak, which is named above it. Where hunters live in the world, they are red at its foot.
- **Two rings** show the average energy, as a share of the most a body can hold, and in a settling world the average diligence.
- **The generation** is the highest one alive. The births and the time the world has run stand by the heading or at the foot.
- **The village** is a row of icons with a count: camps, fires, huts, fields, carts, kilns, metal and engines. A dim icon means there is none, so the row also shows what can still come. Mines, wedges and the rift have an icon only in a world where they play a part.

Hunters that come [by night](Evo-habitats-night#night-and-day) and leave at dawn are no part of these numbers. Hunters that stay are, also the ones you released yourself.

After you load a stored world the bar is complete, but the curve starts empty, because its points are not stored. Its title then says how far back it goes.

The sheet covers about a third of the window. In a low window it leaves parts out instead of shrinking its letters.

While it is open the sheet belongs to itself. A click or a finger that starts on it selects no creature, moves no camera and uses no tool, also not a touch button that happens to lie underneath. On a computer [your hand](Evo-hand) stays usable: it moves up and stands on the sheet's edge.

## What debug mode adds

Whoever studies a world needs exact numbers. In [debug mode](Evo-playing#settings-and-debug-mode) a dark strip above the picture has them: whether the world is running, UPS, the seed, the time, the food eaten, how many are calling, the exact averages, and what was delivered, mined or wedged. If you [helped by hand](Evo-hand#a-touched-run), each tool you used follows with its count. The bar under UPS is full while your computer [keeps up](Launcher-overlays-time#when-the-computer-cannot-keep-up).

Three panels stand above the strip. They appear only on a computer, and only where the window has room for them below the map and beside the brain of a chosen creature:

- **The census** has a row for each living tribe: its color, the school its founders came from, its number of grazers, and a bar with its share of all. In a settling world seven small icons follow, one for each [craft](Evo-settling#the-ladder-of-crafts); an icon fills in as soon as one member of the tribe knows that craft. Below stand the hunters, those of the night included, the food lying around, and the births and deaths of the last minute. The deaths are split into starved, old age and caught, with the marks and colors [of the bodies](Evo-window-traces#the-dead).
- **The chronicle** lists the last five events, newest first: a camp founded, a fire gone out, a craft found. It also tells when a creature with a name has a child or dies, and how. All children of one parent share a line, which counts them. A [line that was sent in](Evo-playing-newcomer#following-the-line) is told by its own panel and not here. In a world that does not settle the panel appears with the first such birth or death.
- **The flows panel** follows below.

## The flows panel

This panel of debug mode appears only in a world with [plants under a star](Evo-bodies-and-ecology-plants). It draws where the energy went during the last whole minute.

Four boxes stand in a row: LIGHT, PLANTS, GRAZERS and HUNTERS. Between them run bands, as thick as the energy that passed from one to the next. Other bands run down to two bars below: LITTER, for what died, and HEAT, for what was burned.

You will notice how little arrives at the right. The lines below say it in numbers, such as GRAZERS TOOK 1/185 OF THE LIGHT. The thickness of the bands follows the square root of the energy. Otherwise the hunters' share would be too thin to see.

The panel is empty until the first whole minute has passed.

## The map

The large world and the open world have no edge, so it is easy to lose everyone. A map at the top left shows the ground that creatures and camps have been near, a dot for each group of creatures, and an outline of what you are looking at. In a [tilted view](Shared-views) that outline is the rectangle around all the floor in the window. In 3D it is therefore larger and reaches ahead. A dot has the color of the largest tribe in the group and grows with the group; a group of hunters alone is red.

Click or drag on the map to look somewhere else. NEXT GROUP, or the G key, takes you to the largest group, then the next largest, and around again. The `-` folds the map to its title and `+` opens it.

In the [large world](Evo-habitats-regions) the map also names its places: MAZE, RIFT, RIVER, and HOME for the meadow when your line began there, else MEADOW. A place your line has not reached is an outline with a dim name. When a grazer first has it in sight it fills with its color, and the river then runs over the whole height of the map.

Click a name to look at the middle of that place. A click just beside a small place, within 22 pixels, counts as well. A click on a dot or inside a place looks exactly there. When you are so far zoomed out that two names would overlap, one moves around its place or is left out.

Two creatures belong to one group when they are within two sense reaches of each other, or are linked by others that are. Groups are worked out again once per simulated second.

## The name of the world

A small panel at the top names the world, such as MAZE WITH HUNTERS. Its card, which the open ground shares, says what this kind of world tests. A mixture of options that has no name of its own gets the nearest one. In a world of one line the [ladder](Evo-playing#one-line) takes this place.

## In the code

The panels are drawn by `render()` in [presentation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/presentation.h), the map with Kinetra's `minimap`, which Dotio uses too. Four things are easy to break:

- **The picture on the sheet is data before it is drawn.** `statistics_picture()` in [statistics.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/statistics.h) places every text, icon and part, and `draw_statistics_picture()` only draws them. The tests and the explain cards read the same places. A new number there needs a text or an icon, and a card.
- **A total over all creatures must leave out the hunters of the night.** The world does not count those that left, so a sum with them would jump at dawn. `census(world, Counted::residents)` leaves them out.
- **The bars of the census glide, so they need a memory.** The session keeps that memory (`census_state_`) and moves it on once per frame. Drawing with a fresh one each time, or moving it twice, makes the bars jump. It lives in the session because the `Application`, which runs without a window, knows nothing about drawing. With calm mode on, the bars do not glide.
- **The sheet is drawn last and reads touches first.** Otherwise a finger on the sheet would also press the button under it.

Groups are found by `creature_clusters()` in [clusters.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/clusters.h).
