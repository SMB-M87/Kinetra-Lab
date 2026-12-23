# Helping Evo's creatures with the hand

You are not only a spectator in Evo. With a right click, or a finger held still, you can drop food where it is needed or give a camp the wood that keeps its fire alive through the night. This page tells what your hand can do, why it runs out, and how the game keeps track of your help.

## Table of contents

- [Three tools to play with](#three-tools-to-play-with)
- [Charges](#charges)
- [Three more in LAB](#three-more-in-lab)
- [Before you click](#before-you-click)
- [By touch](#by-touch)
- [A touched run](#a-touched-run)
- [In the code](#in-the-code)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## Three tools to play with

The panel at the bottom right shows the tools; the one you hold is filled with its own color. Pick one with its number or a click, then right-click in the world. That also works while the game is paused.

| Key | Tool | What it does | When you can use it |
| --- | --- | --- | --- |
| 1 | FOOD | Scatters twelve pieces within 2.5 units of the pointer | Always |
| 2 | WOOD | Gives the camp under the pointer five pieces | Once there is a camp |
| 3 | STONE | Gives the camp under the pointer four pieces | Once there is a camp |

Open the [statistics](Evo-panels#the-statistics-sheet) and the panel rides up on the edge of the sheet, so your hand stays within reach while you read.

The amounts are chosen to matter. A fire burns one piece of wood every twelve seconds, so five keep it burning for sixty, exactly one [night](Evo-habitats-night#night-and-day). Four stones are what a [kiln](Evo-settling-crafts#industry) needs.

A tool you cannot use is dimmed. If the one you hold stops being available, for instance because the last camp is gone, your hand goes back to FOOD.

## Charges

Each tool holds three charges, shown as three squares under its name. Using it spends one. One comes back every ten seconds of the world's time, so faster when you speed the world up and not at all while it is paused. A thin bar at the bottom of the tool fills toward the next.

A click that achieves nothing, such as WOOD where there is no camp, costs nothing. A restart gives you a full hand. Charges belong to your session, not to the world: a stored world does not remember them.

## Three more in LAB

The [LAB view](Evo-playing#two-views-play-and-lab) adds tools for experiments to the same panel, in a second row above the first where the window is too narrow for six. They have no charges. PLAY never has them, also not in debug mode; go back to PLAY with one of them in your hand and you hold FOOD again.

- **FIRE** (4) lights a camp's cold hearth. The first fuel is a gift; after that the camp burns its own wood. Only in a settling world.
- **DROUGHT** (5) halves the growth of all wild food for a minute, wherever you click. Fields ripen as before. A second click during a drought does nothing. With [plants under a star](Evo-bodies-and-ecology-plants) the loss is smaller than half, because thinned plants are less crowded and grow back faster.
- **HUNTERS** (6) releases a pack of three hunters around the pointer, or fewer if the world is nearly full.

HUNTERS needs an example to copy. In the lab's own program that is the world's own hunter founder or a pupil that goes to school for it before the window opens. The launcher's four cards and the world of the release use [one that is stored](Evo-schools-and-duels-world#the-hunter-beside-the-world). A world you load with `--load-world` that has no hunters has none, so there the tool stays dimmed.

The hunters you release are not replaced when they die. They live as long as they catch enough.

## Before you click

The pointer shows what a right click would do. FOOD and HUNTERS draw a ring where things will land: on the floor under the pointer, also when the [view is tilted](Shared-views). WOOD, STONE and FIRE draw a ring around the camp that would get it, with a line of text such as RIGHT CLICK: GIVE WOOD. When a click would do nothing you see a small dim ring and the reason: NO CAMP HERE, or NO CHARGE LEFT: IT REFILLS.

DROUGHT has no place, so it has no ring. While one runs, a countdown stands at the top right and a band of its color lies along the edges of the window.

## By touch

On a phone the panel makes way for three round buttons, 1 to 3, each with its name and its charges as dots. Tap one to pick it. Then hold one finger still in the world for 0.4 seconds: a ring closes around your finger, and when it is closed the tool is used there.

In LAB a second column stands left of these, with FIRE, DROUGHT and HUNTERS as 4 to 6. There both columns move up when the statistics or a creature's panel open below them. In PLAY the statistics cover the buttons.

One finger can mean three things, and they never mix. A quick tap selects a creature. A drag moves the camera. A hold uses the tool. If you prefer two hands, keep a thumb on a tool button and tap the world with another finger, and the tool is used at once.

A hold does nothing on top of a panel, the map or a button.

## A touched run

Helping a tribe spoils a measurement. As soon as you use any tool the world is marked as *touched*, and the statistics of [debug mode](Evo-panels#what-debug-mode-adds) count each tool you used: `Food by hand 12`, `Wood by hand 5`. A stored world keeps those counts, so a run you helped is never mistaken for one that made it alone.

Each touch that counted is written to the [run log](Shared-diagnostics-log) as a command, such as `hand wood 3 -4`. [A program](Evo-reference-control) can use the same six tools with these words.

## In the code

What a tool may do, the panel's layout and its charges are plain logic in [hand.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/hand.h), and tests check them without a window. The amounts are settings of the world, such as `hand_wood`. The hold is timed by Kinetra's `LongPress`.

The panel has no fixed place, because other things want the same corner: the statistics sheet, the whole brain that debug mode shows, the map, and LAB's SEE row beside it. So `hand_toolbar()` lays it out at the bottom right of whatever room it is given, and `placed_hand()` in [presentation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/presentation.h) works out that room. LAB's creature panel comes after it and takes what is left above the hand. These rules keep it right:

- **Everyone asks `placed_hand()`.** Drawing, clicks and explain cards use its answer, so a tool you see is a tool you can click.
- **A new panel along the bottom or the side must be one of its obstacles.** Otherwise the hand lies on top of it and takes its clicks. Two overlaps are accepted. In debug mode in the open world, a small window with the statistics and a brain open has no free place, so the hand covers the top edge of the brain panel but none of its buttons. And in a window of 640 by 480 with the statistics open, LAB's six tools reach over the map.
- **Under the top rows means under `chrome_bottom()`.** There can be one row, two, or three with the SEE strip, so the height of the toolbar says too little ([lab_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/lab_view.h)).
- **A new sheet in LAB belongs in `thumb_floor()`.** That is the height at which the phone's buttons stand; both columns are in `HandControls` ([hand_controls.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/hand_controls.h)).
