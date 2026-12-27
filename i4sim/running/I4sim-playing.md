# Playing i4sim

You choose a factory floor, press RUN and watch. From there you can move around, ask a mover why it stands still, send it somewhere yourself, or break it. This page explains what you see and which key does what.

## Table of contents

- [Choosing a floor](#choosing-a-floor)
- [Moving around](#moving-around)
- [Controls](#controls)
- [Rings around a mover](#rings-around-a-mover)
- [Asking why](#asking-why)
- [The status strip](#the-status-strip)
- [Messages](#messages)
- [On a phone](#on-a-phone)

[i4sim](I4sim) · [Documentation index](Home)

## Choosing a floor

i4sim opens on pages of cards. The first is NEW FLOOR, where you [draw a floor of your own](I4sim-editor), the second is OPEN A FILE, for [a floor that somebody sent you](I4sim-floors#giving-a-floor-to-somebody-else), and after them come [the floors you made](I4sim-floors). Then six *showcase scenes*: small floors that show one traffic situation, such as two movers that meet in a corridor. Last are the *blueprints*, five whole factories.

Choose a card and press RUN. A scene repeats itself, so you can watch it as often as you like; the [blueprint guide](I4sim-blueprints#showcase-scenes) describes each. A blueprint loads paused, with a RUN button in the middle of the screen. The launcher's i4sim page has the same cards.

EDIT in the top bar pauses a run and opens its floor in the editor. Change something, press CONTINUE, and [the same run goes on](I4sim-editor-paused-run).

## Moving around

The camera follows the pointer only. Drag with the left button or one finger to move the floor: the spot under the pointer stays under it. The wheel or a pinch zooms, but only in debug mode. `F` fits the whole floor in the window again, also after you changed the view.

The arrow keys, WASD and a gamepad do not move the floor, because there is no player to steer. A press that begins on a panel, on the debug menu or on the inspector never moves the floor.

## Controls

| Input | What it does |
| --- | --- |
| Left click | Selects the mover or producer under the pointer |
| Left click on free floor | Picks the aisle there, if nothing is selected; otherwise clears the selection of a producer or an aisle |
| Shift + left click | Sends the selected mover there |
| Right click | Selects, and also breaks or repairs the mover, or stops or starts the producer |
| Shift + right click | Only selects |
| B | Breaks or repairs the selected mover, stops or starts the producer, closes or opens the aisle |
| U | Rushes the product that the selected mover carries |
| Q / E | Halves / doubles the ticks per second |
| R | Restarts with the same seed and settings |
| G | Turns the stream of new products on or off |
| F | Fits the floor in the window |
| TAB | Shows the factory in the [next view](Shared-views): 2D, 2.5D or 3D |
| P | Opens the report of the run so far |
| C | Compares two runs side by side |
| Ctrl / Shift + Ctrl | Opens the settings / the debug menu |
| Space, T, V | In debug mode: pause, one tick, slow motion |
| 1 to 6 | In debug mode: the layers grid, heatmap, paths, forces, borders and detection |
| Escape or M | On the page of cards: closes a floor's panel, or leaves i4sim |

A click counts when you release a button that stayed still, so a drag never selects anything.

Slow motion is a factor on top of the speed you set with Q and E: at 200 ticks per second and slow motion ¼, the factory runs 50. The [time controls](Launcher-overlays#time-controls) are the same in every lab. While you wait for RUN, Space starts the factory too, in debug mode.

What B, U and the right click cause, and how the floor recovers from it, is on [breaking things on purpose](I4sim-disruptions). C is explained in [two runs side by side](I4sim-comparison), P in [the run report](I4sim-run-report).

A restart keeps the settings you changed. That is deliberate: change a setting, press R, and you see the same factory with the same products under the other setting.

## Rings around a mover

On a floor with dozens of movers it is easy to miss the one that just got stuck. So a ring appears around a mover at three moments, grows for a quarter of a second and is gone. Its color tells what happened:

- **Red:** the mover is stuck, or it broke down.
- **Gray:** it can move again. Repair a mover that is also stuck, and the gray ring waits until it is really free.
- **Gold:** it finished an order.

To see the first two for yourself, select a mover and press B twice.

The ring moves along with its mover. It runs on real time, so it also finishes while the factory is paused or in slow motion. There are at most sixteen rings at once; on a very busy floor a new one takes the place of the oldest. Loading or restarting a floor starts without rings, and [two runs side by side](I4sim-comparison) show none.

In calm mode the ring does not grow. It stands still around the mover for the same quarter of a second.

## Asking why

Two tools answer the question "why does it do that?".

**The inspector** opens when you select a mover. It shows the mover's state, its route, the forces on it, the passing plan it is part of, and what it is waiting for if it stands still. LOCKED keeps the camera on the mover.

**The layers** draw the simulation's thoughts on the floor: the routes, the crowded cells, the zones where only one mover may enter. The layer AIDS shows what a mover's steering took into account in the last tick.

![The AIDS layer: what one mover's steering took into account](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/i4sim-aids.png)

Neither tool changes the run. They compute only what you asked to see, and the factory comes out the same with and without them.

For anything on screen that you do not recognize there is the `?` button in the toolbar. While it is on, pointing at a thing shows a card that explains it. The factory keeps running. The texts are on i4sim's [cards page](I4sim-docs-cards), and [explain cards](Labs#explain-cards) tells how they work in every lab. On the page of floors the cards do not show yet.

## The status strip

The dark strip at the bottom left holds the totals of the run and its motion settings: names in grey, values bright. "Running" or "Paused" has a dot that lights up while the factory runs.

The value UPS, *updates per second*, has two numbers: the rate the program reaches and the rate you asked for. Under them lies a thin bar. It is full when your computer keeps up, and shorter when it does not. The factory is then slower than you asked, but it is still the same factory: the rate changes only the pace, never the result.

Every time on screen is in simulated seconds, never in ticks. How finely the simulation cuts its time is a numerical choice, and it should not show in what it measures.

With a traffic policy on, the strip counts the movers that wait for it: `Park wait`, `Cross wait` for junctions, `Lane wait` for corridors, `Exit` for movers that wait until there is room behind a zone. `Retreat` counts the movers backing out of a corridor.

A closed aisle is drawn dark with grey hatching and a striped barrier at both ends, which stands up in 2.5D and 3D; a mover with a rushed product with a double frame and a double chevron. Shapes carry the meaning, so it does not depend on seeing color. The [colors](I4sim-docs-cards#colors) that do carry meaning are chosen to stay apart for every kind of color vision.

## Messages

A goal or a setting that the simulation refuses changes nothing and tells you why, on a small card under the toolbar with an amber `!`. It stays three seconds and fades in one more. In calm mode it disappears at once instead of fading.

## On a phone

A tap works as a left click, and one finger drags the floor. There is no move stick, and no button on the floor itself, so the strip keeps the full width. On a phone held upright its lines wrap; the text does not get smaller.

What a keyboard does elsewhere is reached like this:

- Next to a selected mover, producer or aisle stands a button, a *chip*: BREAK or REPAIR, STOP or START, BLOCK AISLE or OPEN AISLE. A mover that carries a product has a second one, RUSH.
- REPORT, COMPARE and EDIT are buttons on the toolbar.
- RESTART FLOOR is a row of the debug menu, under SINGLE TICK.
