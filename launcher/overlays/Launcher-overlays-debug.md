# Looking inside a lab with the debug menu

The debug menu opens the hood of a lab while it is running. You can see what every body is up to, change the numbers the simulation works with, and switch whole parts of it off to see what they were for. This page goes through it from top to bottom, for whoever uses it and for whoever adds a row.

## Table of contents

- [Opening it](#opening-it)
- [From top to bottom](#from-top-to-bottom)
- [The inspector](#the-inspector)
- [Zoom](#zoom)
- [Switching systems off](#switching-systems-off)
- [Adding a row](#adding-a-row)

[Panels in every lab](Launcher-overlays) · [Documentation index](Home)

## Opening it

Shift+Ctrl opens and closes the menu at the top left, and switches debug mode on if it was off. With debug mode on there is also a DEBUG button beside `?`.

Demo and i4sim start with debug mode on and most of what it draws switched on too: speeds and routes in Demo, and in i4sim everything except the heat map and the contact shapes. Dotio starts with it off, since it is a game first.

Whatever you do inside the menu stays there. A click on a row does not shoot, and the wheel scrolls the menu instead of zooming.

## From top to bottom

The menus of Demo, Dotio and i4sim have the same shape. One section is open at a time.

| Section | What is in it |
| --- | --- |
| SIMULATION | Pause and single step, [the two rates](Launcher-overlays-time), a few switches of the lab, zoom and camera |
| LAYERS | What is drawn over the world, each row in the color of what it draws |
| One or two sections of values | Numbers the simulation reads while it runs: MOTION and AGENTS in Demo, ENEMIES and SPAWNING in Dotio, MOTION and TRAFFIC in i4sim |
| SYSTEMS | The parts of a tick, each with a check |

Below a line, Demo and Dotio have RESET PARAMETERS, which puts every value back. In i4sim it stands in MOTION.

Evo's menu is shorter: pause, step, rates, restart and zoom at the top, then LAYERS, OVERLAYS and SYSTEMS. It has no values to tune. The four rules of its world that you may change are [sliders in LAB](Evo-rules), outside debug mode.

[Reading the debug layers](Shared-architecture-layers) explains what the drawn lines and arrows mean. What each row does in one lab is in that lab's page of cards, and on the screen itself when you turn on `?`.

## The inspector

Click a body in debug mode and its inspector opens at the top right: its speed, its goal, the values that decided its last step. Menu and inspector can be open together.

- The wheel scrolls it when the pointer is over it.
- The X clears the selection.
- LOCKED keeps the camera on that body ([following one body](Shared-architecture-layers#following-one-body)).
- The graph of FRAME TIMES moves down to make room.

If the settings panel opens, it goes first and the others wait.

## Zoom

You zoom with the wheel, or with the ZOOM row, but not while the pointer is over a panel. In Evo the wheel always works; in the other three only in debug mode. Demo and Dotio keep you within a range that suits playing and let you go much further out in debug mode. Leave debug mode and the zoom comes back within the normal range.

| Lab | Pixels per unit | In debug mode |
| --- | --- | --- |
| Demo | 17 to 100 | 5 to 100 |
| Dotio | 25 to 50 | 2.5 to 50 |
| i4sim | 0.005 to 10, a unit being a millimeter | The same |
| Evo | From half of what fits the world to 120 | The same |

## Switching systems off

A tick of a lab is a row of *systems* that run one after another: find the neighbors, choose a steering, move, solve the contacts. Under SYSTEMS you can switch some of them off. It is the quickest way to find out what one is for. Switch off STEER AGENTS in Demo, for example, and only the physics still moves them.

Because the result is no longer the real lab, the run always admits it:

- its one-line status ends in ` | systems off: ` and their names;
- every line of an [inspector trace](Shared-diagnostics#the-inspector-trace) carries the same list.

With everything on, neither appears, so normal runs and their recordings stay exactly as they are.

It is a tool for looking and never a setting. No scene file, experiment or option can do it. RESET PARAMETERS switches everything on again.

Evo differs in two ways. It has no RESET PARAMETERS, and a RESTART keeps what is off. And a world that is stored with a system off [says so in its file](Evo-reference-files#versions), because it could not go on the same way otherwise.

Not every system has a row. It gets one only when the systems after it can do without its output. A system that a normal setting already switches has none either, since two switches for one thing would contradict each other. The lab's own page says why each may be off.

In the code, a lab lists its systems once, as `kinetra::SystemSwitch` values, and `kinetra::add_system_rows` builds the section in the order of the tick.

## Adding a row

A row is a plain value, `kinetra::DebugEntry`, made in the logic of a lab. No window is involved, so a test can build the menu, press a row and look at what changed.

- Rows that every lab has come from [debug.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/debug.h): `add_run_rows`, `ups_entry`, `zoom_entry`. Do not write your own version.
- Give the section its names (`name_rows`). A row then has a fixed name such as `dotio.systems.move_enemies`, by which the [log](Shared-diagnostics-log#changes-made-by-hand) reports it and [a program](Shared-diagnostics-control) can press it.
- Write a [card](Shared-cards) for it. A test fails as long as there is none.
- Let RESET PARAMETERS put it back, if it changes a value.

A session must also take the menu's clicks away from the world before it reads its own input. Look at how an existing lab does it; a held mouse button and the wheel are easy to forget.
