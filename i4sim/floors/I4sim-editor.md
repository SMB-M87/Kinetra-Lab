# Drawing a factory floor in i4sim

You watch a factory jam and think: with one more station this would not happen. In i4sim you can try that. You put stations, movers and walls on a floor of your own, press RUN, see what goes wrong, and change it. This page tells how to work with the editor, what it checks for you, and how the code behind it is divided.

## Table of contents

- [Try it](#try-it)
- [The controls](#the-controls)
- [Placing and moving](#placing-and-moving)
- [When an edit is refused](#when-an-edit-is-refused)
- [Problems on the floor](#problems-on-the-floor)
- [Run, look, change again](#run-look-change-again)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[i4sim](I4sim) · [Pausing a run](I4sim-editor-paused-run) · [Keeping your floors](I4sim-floors) · [Playing i4sim](I4sim-playing) · [Documentation index](Home)

## Try it

Start i4sim and choose the first card, **NEW FLOOR**. You get a small floor that already works: one station of each kind and three movers. Click the Kuka and press DELETE: a list says that no order can start without one. Press UNDO, then RUN, and the factory starts.

## The controls

| What | Keyboard and mouse | Touch |
| --- | --- | --- |
| Place a piece | Choose it in the list, click a free cell | The same, with a tap |
| Draw walls | Choose WALL and drag | The same |
| Select a piece | Click it; again for the next piece in that cell | Tap |
| Move a piece | Drag it | Drag |
| Turn, copy, delete | TURN, COPY, DELETE on its card; also Delete or Backspace | The buttons |
| Undo, redo | UNDO, REDO; Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | The buttons |
| Zoom | Wheel | Two fingers |
| Slide the view | Drag with the right button, when zoomed in | Two fingers |
| See the whole floor | F | Two fingers together |
| Change the size | − and + under the pieces | SIZE, then − and + |
| Let go | Escape: first the drag, then the selection, then the chosen piece | × on the card |
| Back to the list of floors | BLUEPRINTS in the settings | The same |

The `?` button explains every part of the screen, as in a run.

## Placing and moving

The floor is a grid, and each piece takes one cell. There are four kinds of *station* (Kuka, Staubli, Viper and Manuel), *movers* and *walls*. What each station does is in [from order to product](I4sim-production).

A station also has a **stop**: the square beside it where a mover stands while the station works. Select a station and a dashed line shows it. A new station takes the first free side, trying below, left, above and right. TURN puts the stop on the next free side. Movers may drive over a stop, but no piece can stand on it.

COPY puts a second piece on the nearest cell where it fits, and selects it. A copied or moved station keeps its stop on the same side if it can.

A floor has 1 to 10,000 cells. Make it smaller and the pieces that no longer fit go; a line says how many, and UNDO brings them back. A station that loses only its stop turns to a free side first.

UNDO goes back up to 100 changes. A whole drag, or a whole line of walls, is one change.

## When an edit is refused

Nothing changes, and a short line says why: "Something already stands there", "A mover stops there for a station" or "No free cell beside it for a mover to stop". While you drag a piece, a cell where it cannot go is marked. A line of walls skips the cells that are taken and draws the rest.

## Problems on the floor

After each change the editor looks for mistakes that keep orders from finishing:

| The list says | Color | Because |
| --- | --- | --- |
| No mover can reach Viper_1 | Red | Every way to its stop is closed |
| No way from Kuka_1 to Viper_1 | Red | An order needs both, and the same mover cannot drive between them |
| APM4220_2 cannot move | Red | It stands in a closed cell |
| There is no Kuka | Yellow | No order can start |
| There are no movers | Yellow | Nothing carries the orders |

Press a red one and the view moves to its cell. RUN works anyway and then reads RUN ANYWAY, because seeing what goes wrong is a good way to understand it.

**An empty list is no promise.** The editor judges whether a way *exists*, not whether movers block each other on it. Two movers that meet in a one-lane passage can still lock each other in. That is what the run is for.

## Run, look, change again

```mermaid
stateDiagram-v2
    state "Start screen" as List
    state "Editor" as Editor
    state "Run" as Run
    List --> Editor: NEW FLOOR, EDIT, EDIT A COPY
    List --> Run: RUN
    Editor --> Run: RUN or CONTINUE
    Run --> Editor: EDIT in the top bar
    Editor --> List: BLUEPRINTS
```

*Takeaway:* from every run you can go to the editor of that floor and back, and most runs can go on where they were.

**EDIT** stands last in the top bar of a run, after COMPARE. It pauses the run and opens the editor on the same floor. With **CONTINUE** the same movers go on with the same orders on the floor you changed; **FROM 0:00** starts it from the beginning. What the paused run shows you, and what you read before you delete a busy piece, is on [pausing a run to change its floor](I4sim-editor-paused-run).

A run that has a scenario, is finished or has not begun [cannot go on](I4sim-editor-paused-run#which-runs-can-go-on). The editor then offers RUN. If that run had begun, a line says "The run stopped at 0:42." and the button reads RUN FROM 0:00.

What you find in the editor depends on where the run came from:

- **From the editor:** your floor with its selection and everything you can undo. EDITOR in the settings does the same.
- **From one of [your floors](I4sim-floors):** that floor.
- **From a floor that comes with i4sim:** a copy. The original never changes. A showcase scene loses its scenario, because its goals name movers that you may remove.

EDIT has no key. It is hidden while [two runs](I4sim-comparison) are compared, under the report and while the settings are open.

## Who does what

```mermaid
flowchart LR
    Screen["FloorEditor:<br/>buttons, fingers, drawing"] --> Draft["FloorDraft:<br/>selection, drag, undo"]
    Draft --> Edit["floor_edit:<br/>one edit, or why not"]
    Draft --> Problems["floor_problems:<br/>what stops orders"]
    Edit --> Plan["FloorPlan of<br/>the simulation"]
    Problems --> Plan
```

*Takeaway:* the editor has no idea of its own about which cells are closed; it asks the simulation's floor plan.

An edit takes a floor and gives back a new one, or an `EditRefusal`. It never changes the floor it got. So undo is a list of whole floors, in Kinetra's `UndoHistory`, and everything up to `FloorDraft` ([floor_draft.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control/floor_draft.h)) runs without a window. The edits are in [floor_edit.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/blueprint/floor_edit.h), the problems in [floor_problems.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/blueprint/floor_problems.h).

## Invariants and contracts

- **Every floor that an edit returns can be run and saved.** It passes `check_blueprint`, and `parse_blueprint` reads what `format_blueprint` writes back as an equal floor.
- **A `Piece` is a kind and a place in the floor's list, not an id.** Ids need not be unique in a file. Moving keeps the place; deleting shifts the ones after it, so ask again after an edit.
- **`open_floor` comes first.** It turns the zones of a file into one wall per closed cell. The floor runs as before.
- **`floor_problems` and the simulation agree** on what can be reached.
- **Problems are looked for only after a recorded change,** never during a drag, because on the largest floors it takes a tenth of a second.
- **RUN and FROM 0:00 equal a fresh start** of that floor, tick for tick.

## Known limits

- **DEBUG CONTROLS** stand in the editor's settings but do nothing there.
- **On a phone** the card of a selected piece takes the place of the list of problems. The line under the pieces still counts them.
- **The cells keep their size.** A new floor has cells of 240 by 240 mm, a copy those of its original.

## Tests

`kinetra_i4sim_floor` tries every edit, refusal and problem without a window, among them long rows of random edits. The screen itself, with mouse, fingers and keys, is in `floor_editor_tests.cpp` and `floor_running_tests.cpp`, part of `kinetra_i4sim_explain`.

```sh
ctest --preset dev -R '^kinetra_i4sim_(floor|explain):'
```
