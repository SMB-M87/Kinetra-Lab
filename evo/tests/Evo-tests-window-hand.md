# Testing Evo's hand and what a finger does

The hand's menu can open anywhere: at the edge of the window, over a crowd, beside five open panels, on a phone. If it opened off the screen or closed at once, a player would only see a click that does nothing. The tests therefore try many places and windows instead of a few chosen ones. This page tells what they hold and which helpers a new test can use.

## Table of contents

- [The tools](#the-tools)
- [The flood](#the-flood)
- [The move](#the-move)
- [What a click hits](#what-a-click-hits)
- [Where the menu stands](#where-the-menu-stands)
- [Through the window](#through-the-window)
- [Fingers](#fingers)
- [Writing a test with the menu](#writing-a-test-with-the-menu)

[Testing the window](Evo-tests-window) · [Evo: tests](Evo-tests) · [Documentation index](Home)

What the hand does for a player is on [its own page](Evo-hand).

## The tools

These tests call the `Application` and need no window ([application_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/application_tests.cpp)).

**Charges.** A use spends one of three; an empty tool does nothing and says so. One comes back per ten seconds of the *world's* time, each tool apart, whatever the speed. Time does not count while a tool is full. A restart gives a full hand.

**Who may use what.** One table says which tools work on the ground, a camp and a creature. FIRE, FLOOD, DROUGHT, HUNTERS and MOVE appear only in LAB, with debug mode on or off.

**The sentence keeps its word.** The last line of the menu promises something or refuses it. For every tool, on the ground, at every camp and outside the world, a promise must come true and a refusal must change nothing ([hand_menu_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/hand_menu_tests.cpp)).

**The effect.** Wood gives a camp five pieces and stone four. A drought runs once at a time, with a countdown, and ends. Without a stored hunter, HUNTERS is dimmed and its card says why. A run that was touched says so, and the same touches at the same moments give the same world.

## The flood

[A flood](Evo-hand-flood) changes where everyone can go, so most of its tests are about the world and not about the menu ([flood_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/flood_tests.cpp)):

- **nobody enters and everyone gets out**, large and small, gliding and turning, beside a wall, round a rock and in the maze;
- **nobody without room is pushed deeper**, also when the water covers the whole world;
- **nothing under water can be used**: food, flesh, a camp, a cart, a field, a hut, a stone of the rift; and nothing grows there, also on ground first seen while the water stands;
- **it leaves no trace**: when the water falls, the ground is as free as before;
- **it is stored halfway** and goes on tick for tick, in every kind of world and wherever it can be set.

That a load leaves a worn road for the water and takes it again afterwards is in [road_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/road_tests.cpp), and that the water is drawn, also over a ford and from afar, in [presentation_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/presentation_tests.cpp).

To test a later moment of a flood, tick a copy of the world and start the application from that copy: `Application::world()` cannot be changed.

## The move

[Moving a creature](Evo-hand-move) is one act of the world, behind two clicks in the window. Each half has its own file.

The world's half ([hand_move_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/hand_move_tests.cpp)) holds that the creature stays itself and everybody else stays as they were. Every refusal changes nothing, and ground that nobody has seen stays unseen. A run with a move goes on tick for tick from a stored world, and stone moved by hand counts as no crossing.

The window's half ([hand_move_view_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/hand_move_view_tests.cpp)) plays the two clicks by mouse and by finger, also from afar in the three views, and every way to let go. A creature put at the far edge of the open world is a hard case for everything that is drawn as large as the land: the zoom, the map and the tribes' lands must still show.

## What a click hits

The order is fixed: a creature's body, then a name, then the camp, then a creature near by, then the ground. From afar a camp is as wide as its light, and a creature that is not drawn is not hit.

The edge of the window is the hard part. A grid of clicks over a crowd there must open a menu that stays, wherever the click falls, in every view and by mouse and by finger. A creature whose body shows counts, also when its center lies outside. A cart whose creature is out of sight does not.

## Where the menu stands

The place of the box is one function, so the tests call it for every part of a window, on a desktop and on phones, also with random panels. The box must lie whole in the window, over no panel while a free place is left, and never over the place it belongs to. Where nothing is free it covers as few panels as it can.

The random windows come from Kinetra's `uniform_between` and `uniform_index`, because the distributions of the standard library give other numbers per compiler, and a window that fails on one would never be tried on another.

The box must also stand still while its creature walks or the camera moves, and step aside for a panel that opens over it.

## Through the window

`kinetra_evo_explain_tests` plays whole sessions without drawing ([explain_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/explain_tests.cpp)):

- **each line does its work**, by mouse and by finger, also where it lies over the map, a slider, a creature's panel, the statistics or a phone's round button, and then what lies beneath gets nothing;
- **the menu closes** on a click beside it, on a second click, when its creature dies or its camp is gone, when its place leaves the window, after the last charge and after a restart;
- **the choice stays apart**: a click follows a creature, while a right click or a held finger opens its menu and leaves the chosen one chosen;
- **every line has a card**, and it is as high as a finger needs.

What is drawn is read back [from the pixels](Evo-tests-window#reading-pixels-back): the lit line in its tool's color, the ring on the floor in each view, and the thin frame of a drought.

## Fingers

On a phone one finger can mean three things. The suite plays each of them, and the mixtures:

- a tap selects and opens the menu, a drag moves the camera, a hold of 0.4 seconds opens only the menu;
- the first tap on a line lights it and the second uses it; in explain mode a tap lights it and never uses it;
- a finger that has opened a menu by holding does nothing more until it lifts, also with a second finger down;
- a drag that begins on the map, a button, a panel or the menu moves no camera;
- a tap or hold on the open statistics sheet reaches nothing beneath it;
- after a pinch, after the window lost focus, or in explain mode, a hold opens nothing.

With the mouse, a drag keeps the point you grabbed under the pointer. Arrow keys, WASD and a gamepad must do nothing in the world; in the open settings panel they walk the rows. Space, T and V pause, step and slow the world only in debug mode.

## Writing a test with the menu

Use the helpers in [hand_session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/hand_session.h): `open_hand` opens the menu at a place, by a right click or a held finger, `press_line` presses a line by the name of its card, and `use_hand` does both, with the second tap where a finger needs it. Three things are easy to trip over:

- **Run one frame before you work out where to click.** The first one fits the camera to the world.
- **Wake the touch controls with `wake_touch`.** An ordinary tap wakes them too, but opens a menu.
- **A hold takes six frames of 0.1 seconds.** The frame in which the finger lands does not count.
