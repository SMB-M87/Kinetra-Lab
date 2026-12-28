# Testing Evo's window and the hand

What a player sees and touches is the hardest part to test, and the part where mistakes are noticed first. Evo splits it in three. Most of it runs without a window. A few cases draw a real frame and read the pixels back. And one suite walks over the whole screen to check that everything on it can be explained.

## Table of contents

- [A session without a window](#a-session-without-a-window)
- [The hand](#the-hand)
- [Smooth drawing](#smooth-drawing)
- [Reading pixels back](#reading-pixels-back)
- [The three views](#the-three-views)
- [The levels of the zoom](#the-levels-of-the-zoom)
- [Everything has a card](#everything-has-a-card)
- [The map and the card at the end](#the-map-and-the-card-at-the-end)
- [Fingers](#fingers)
- [Tests that share one cursor](#tests-that-share-one-cursor)

[Evo: tests](Evo-tests) · [Documentation index](Home)

## A session without a window

The class `Application` is the game without its drawing: camera, clock, selection, hand. [application_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/application_tests.cpp) plays it by calling it. Pause, a single tick and speed must do what they say. Slow motion at a quarter takes four times the frames and must run *exactly* the ticks of normal speed. A restart of a stored world is that world again.

Switching between PLAY and LAB may change nothing in the world. Two worlds run side by side, one that switches every seventh frame and one that never does, and their fingerprints must agree. What LAB's panel says about a creature is checked in [inspection_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/inspection_tests.cpp).

Groups and overlays are checked the same way. A group from the fast search must equal one found by flooding over all pairs. Every piece of food is counted once in the food overlay, and the light overlay marks exactly the cells a fire lights.

## The hand

Each tool has a preview, a use and a reason not to work, and all three are tested.

**Charges.** A use spends one of three; an empty tool does nothing and says so. One comes back per ten seconds of the *world's* time, each tool apart, whatever the speed. Time does not count while a tool is full. A restart gives a full hand.

**Who may use what.** FOOD, WOOD and STONE are for playing, the other three appear only in LAB, with debug mode on or off. Going back to PLAY puts FOOD back in the hand. WOOD and STONE wait until there is a camp.

**The effect.** Wood gives a camp five pieces and stone four. A click where there is no camp changes nothing. A drought runs once at a time, with a countdown, and ends. Without a stored hunter, HUNTERS is dimmed and its card says why.

A run that was touched says so. The same touches at the same moments give the same world.

## Smooth drawing

The window draws creatures *between* two ticks. The test runs a copy of the world and checks that each creature is drawn on the line between its last two positions, at the share of the clock. Three cases are easy to get wrong: a creature born in the last tick, a death that shifts everyone's place in the list, and a pause.

Legs must stand still when the body does, and turn twice as far for twice the distance. A lean grows with the turn and keeps its side.

## Reading pixels back

The suite `kinetra_evo_graphics:` needs OpenGL. It draws a frame and looks at the colors ([presentation_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/presentation_tests.cpp)): a creature in its tribe's color, a hunter with a ring and a dark core, nothing outside the walls. It goes on with a camp's fire and light, a kiln's smoke, a drought's band at the edges, the plants at noon and at midnight, and the green flash after a meal.

A film must be, byte for byte, the GIF of what the window showed. It has one picture for the start and one per frame, each shown for the right time, and the same world films to the same file. Whether a GIF holds the pictures that went in is the engine's to test, because the engine writes it.

## The three views

[What a click means](Shared-views#what-a-click-means) at an angle is tried without a window, in [pointing_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/pointing_tests.cpp): a click on a creature's top and one beside it, a wall in front, the hand, a drag. TAB is pressed at awkward moments, such as during a drag or while you type a name. [picking_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/picking_tests.cpp) guards the heights, and [scene_view_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/scene_view_tests.cpp) draws: every kind of thing shows its own color where a click finds it, and one seed gives one run in every view.

## The levels of the zoom

One tap must show [the whole explored land](Evo-window-zoom), in a small window and a large one, and a creature up close must fill more than half of the view. [zoom_levels_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/zoom_levels_tests.cpp) checks this without a window. It also holds that no spot belongs to two tribes, that a line ends where the sense feels something, and that a tap on WORLD leaves a paused world as it was.

[zoom_bar_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/zoom_bar_tests.cpp) plays the bar by mouse and by finger. It must lie free of every panel, no press may fall through it, and from afar no click may pick a creature that is not drawn.

## Everything has a card

Pressing `?` explains whatever is under the pointer. A new button without a card would be a hole that nobody notices. So `kinetra_evo_explain_tests` starts the worlds of Evo without a window, opens every panel, layer and menu, and requires that *nothing on screen lacks a card* ([explain_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/explain_tests.cpp), with the texts on the [cards page](Evo-docs-cards)). If you add something to the screen, this fails until you explain it.

It also checks what lies on top. A creature inside a debug circle keeps its own card, and in a camp each fire, hut and pile keeps its card over the ground beneath it.

The same suite guards the layout. Buttons in the top row must not overlap, in the launcher's smallest window and in a large one. The hand must keep clear of the map and of the brain panel's buttons, with the statistics open and shut, and every tool that is drawn must pick when you click it. The statistics sheet stays shut until STATS opens it.

The picture on that sheet is plain data, so the tests read it without drawing. Its numbers must be the world's own, checked in a world where every count is different. At every tick the lives must add up to the founders, the births, the rescued and the hunters released by hand, also through nights with a pack. No two parts may overlap or leave the sheet, in windows from a small phone to a large desktop. In a window that is too low nothing may be drawn smaller or without room. The colors, rings and icons themselves are checked in the window's pixels.

PLAY and LAB are tried in five windows, from 1280 by 800 down to a phone of 360 by 640 and one in landscape, with the statistics open and shut. Nothing may overlap there, except what the test names in `known_to_overlap`. A new panel goes into its list `chrome`.

## The map and the card at the end

Both are tried without a window, on sizes from a phone to a desktop.

On the map no name may overlap another or leave the map, at any size of the land ([places_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/places_tests.cpp)). A tap within 22 pixels of a place puts the camera inside it, and the world's fingerprint stays the same. A place fills when the line reaches it, not when the camera does.

The [card at the end](Evo-playing-end) and its buttons, SEND among them, must fit from 360 pixels wide to a phone on its side ([end_screen_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/end_screen_tests.cpp)). Every key, click and tap that starts the next run is tried, also too early, and none of them may reach the world or the hand behind the card.

## Fingers

On a phone one finger can mean three things. The suite plays each of them, and the mixtures:

- a tap selects, a drag moves the camera, a hold of 0.4 seconds places, once;
- a hold over a creature places and does not also select it when the finger lifts;
- a finger that has placed does nothing more until it lifts, also with a second finger down;
- a drag that begins on the map, a button or a panel moves no camera;
- a tap or hold on the open statistics sheet reaches nothing beneath it;
- after a pinch, after the window lost focus, or in explain mode, a hold places nothing.

With the mouse, a drag keeps the point you grabbed under the pointer. Arrow keys, WASD and a gamepad must do nothing in the world; in the open settings panel they walk the rows. Space, T and V pause, step and slow the world only in debug mode.

## Tests that share one cursor

A film may show nothing of the mouse that happens to lie over the window: two films of one world must stay the same file, wherever that mouse is. So Evo draws the hand's ring, and the frame of a drought, at the pointer in the input its session was last given, never at the desktop's. In play the two are the same mouse; a film is given no pointer, so it has no ring.

A case about the ring therefore gives the session a pointer or a finger, and leaves the desktop alone. Only the cases that prove the rule move the *real* mouse pointer: they put it over the window and check that the picture does not follow it.

On Windows all programs on a desktop share that pointer, so two such cases at the same time disturb each other. For that reason every case of `kinetra_evo_graphics:` holds the lock `os_cursor` and they run one after another. A separate test (`kinetra_evo_graphics_cursor_lock`) fails when a new case lacks it.

Every place the pointer is sent to must lie on a desktop of 1024 by 768, the size of a GitHub Windows runner.

To see such a clash on Linux, run with `SDL_VIDEODRIVER=x11` on one shared `Xvfb :N -screen 0 1024x768x24`. The `offscreen` driver in the presets hides it.
