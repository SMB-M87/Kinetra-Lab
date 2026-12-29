# Helping Evo's creatures with the hand

You are not only a spectator in Evo. Click a hungry family's camp, and a small menu beside it offers food, or the wood that keeps its fire alive through the night. This page tells what your hand can do, why it runs out, and how the game keeps track of your help.

## Table of contents

- [Click a thing, choose a line](#click-a-thing-choose-a-line)
- [What works where](#what-works-where)
- [Charges](#charges)
- [Five more in LAB](#five-more-in-lab)
- [When the menu closes](#when-the-menu-closes)
- [By touch](#by-touch)
- [A touched run](#a-touched-run)
- [In the code](#in-the-code)

Subpages: [What a flood does](Evo-hand-flood) · [Moving a creature](Evo-hand-move)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## Click a thing, choose a line

It is dusk, and the fire of your camp burns low. Click the camp. A menu opens beside it with the camp's name and three lines: FOOD, WOOD and STONE. Point at WOOD: a ring lights up around the camp, and the last line of the menu says "Gives this camp 5 pieces of wood." Click the line, and the camp has them.

It works like that everywhere. You click the ground, a camp or a creature, and the menu lists only the tools that work there. The lit line shows its reach in the world *before* you use it, so nothing happens that you did not see coming. The first line is lit when the menu opens. All of this also works while the game is paused.

A line that cannot work at this moment stays in the menu, dimmed, and the last line says why: "The fire burns already." Clicking it does nothing and costs nothing.

A click also chooses, as it always does: on a creature it follows that creature, and on the ground or a camp it lets go of the one you followed. Do you want to help somewhere without letting go? A right click opens the same menu and leaves your creature chosen.

When things lie close together, [one rule](Shared-views#what-a-click-means) decides which of them you clicked.

## What works where

| Tool | Click | What it does |
| --- | --- | --- |
| FOOD | Anything | Scatters twelve pieces within 2.5 units of the place, or of the creature or the middle of the camp |
| WOOD | A camp | Gives the camp five pieces |
| STONE | A camp | Gives the camp four pieces |

The amounts are chosen to matter. A fire burns one piece of wood every twelve seconds, so five keep it burning for sixty, exactly one [night](Evo-habitats-night#night-and-day). Four stones are what a [kiln](Evo-settling-crafts#industry) needs.

## Charges

Each of these three tools holds three charges, shown as three squares on its line. Using it spends one. One comes back every ten seconds of the world's time, so faster when you speed the world up and not at all while it is paused. The square that comes back fills from the bottom.

A restart gives you a full hand. Charges belong to your session, not to the world: a stored world does not remember them.

## Five more in LAB

The [LAB view](Evo-playing#two-views-play-and-lab) adds tools for experiments to the same menus. They have no charges. PLAY never has them, also not in debug mode.

- **FIRE**, at a camp, lights its cold hearth. The first fuel is a gift; after that the camp burns its own wood.
- **FLOOD**, on the ground, lets water rise within 6 units of the place for a minute. Nobody can enter, whoever stands there is washed out unharmed, and a camp in it loses its fire but not its stock. [What a flood does](Evo-hand-flood) tells the rest.
- **DROUGHT**, on the ground, halves the growth of all wild food for a minute, wherever you click. Fields ripen as before. With [plants under a star](Evo-bodies-and-ecology-plants) the loss is smaller than half, because thinned plants are less crowded and grow back faster.
- **HUNTERS**, on the ground, releases a pack of three hunters around the place, or fewer if the world is nearly full. The ring shows how many.
- **MOVE**, on a creature, takes it up, and your next click [puts it down there](Evo-hand-move).

DROUGHT works everywhere, so it has no ring: while its line is lit, a thin frame lies along the edges of the window. While a drought runs the frame is thicker. A drought and a flood can run side by side, each with its countdown at the top right, but there is never a second of the same kind.

HUNTERS needs an example to copy. In the lab's own program that is the world's own hunter founder or a pupil that goes to school for it before the window opens. The launcher's cards use [one that is stored](Evo-schools-and-duels-world#the-hunter-beside-the-world). A world you load with `--load-world` that has no hunters has none, so there the line stays dimmed.

The hunters you release are not replaced when they die. They live as long as they catch enough.

## When the menu closes

After FOOD, WOOD or STONE the menu stays open while that tool has a charge left, so three gifts are not three menus. After the last charge, and after each tool of LAB, it closes.

You close it yourself with a click on the ground, which then does nothing else, or with a second click on the same camp or creature. A click on *another* camp or creature opens the menu of that one.

It also closes when there is nothing left to stand beside: the creature died, the camp is gone, or its place left the window. The settings, typing a name, CINEMA and the card at the end close it too.

The box holds still while the camera moves or the creature walks, so you can press it. A dotted line keeps it tied to what you clicked. It moves only when a panel opens over it or its own size changes.

## By touch

A quick tap does what a click does, and a finger held still for 0.4 seconds what a right click does. A ring closes around the finger while you hold. A drag still moves the camera.

A finger cannot point without pressing. So in the menu the first tap on a line lights it and shows its reach, and a second tap uses it. The line that is already lit needs one tap. While [`?`](Shared-cards) is on, a tap shows the line's card and uses nothing.

A hold does nothing on top of a panel, the map or a button.

## A touched run

Helping a tribe spoils a measurement. As soon as you use any tool the world is marked as *touched*, and the statistics of [debug mode](Evo-panels#what-debug-mode-adds) count each tool you used: `Food by hand 12`, `Wood by hand 5`. A stored world keeps those counts, so a run you helped is never mistaken for one that made it alone.

Each touch that counted is written to the [run log](Shared-diagnostics-log) as a command, such as `hand wood 3 -4`. [A program](Evo-reference-control) can use the same tools with these words.

## In the code

Nearly everything about the menu works without a window, so tests can check it there.

- **A tool is one row of a table.** `hand_tool_uses` in [hand.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/hand.h) says on what it works, and `play_tool_count` separates PLAY's tools from LAB's. Its sentence and its reach come from `Application::hand_preview()`, its color and [card](Evo-docs-cards#the-hand) from [hand_menu_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/hand_menu_view.h), where `draw_hand_reach()` draws the ring. The amounts are settings of the world, such as `hand_wood`, and its count is a field of `Tally`. Each tool makes the menu one line higher, so look at it in a low window too, such as 844x390.
- **What was clicked has one answer.** `thing_at()` in [hand_menu.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/hand_menu.h) gives it for every way to open the menu. It names a creature only when `spot_in_window()` finds a place for it in the window, and the menu's anchor asks that same function. A new way to pick something must do so too, or a menu closes as soon as it opens.
- **Where the box stands is one function,** `hand_menu_corner()`. It gets the size, the place and the room, and takes the free spot nearest the place, first at its right. In a small window full of panels no spot is free; then it covers as few of them as it can.
- **A new panel belongs in `panel_places()`** ([newcomer_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/newcomer_view.h)), or the menu opens over it. The [zoom bar](Evo-window-zoom#the-bar) cannot be in it, because it finds its own place through that list; `place_hand_menu()` adds it.
- **A press on the menu is the menu's,** whatever lies beneath. Whoever takes presses before the world does must first ask `on_hand()` in [session.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/session.cpp).
