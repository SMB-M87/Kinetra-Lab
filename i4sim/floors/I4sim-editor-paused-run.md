# Pausing an i4sim run to change its floor

A floor has been running for a while, and one station has a queue. Would a second station help? You could add one and start again, but then you wait until the factory is as busy as it was. So you can also stop the clock, change the floor, and let the same movers go on with the same orders. This page tells how that works on the screen, what you read before you delete a busy piece, and which rules the code keeps.

## Table of contents

- [Try it](#try-it)
- [The two ways on](#the-two-ways-on)
- [Which runs can go on](#which-runs-can-go-on)
- [What a deletion does](#what-a-deletion-does)
- [Placing a piece under a deleted name](#placing-a-piece-under-a-deleted-name)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[The editor](I4sim-editor) · [Changing the floor of a run](I4sim-floor-change) · [What the orders do](I4sim-floor-change-orders) · [Documentation index](Home)

## Try it

Choose NEW FLOOR, press RUN and wait until the movers carry orders, about 40 seconds. Press **EDIT** in the top bar. Everything stands still where it is, and a green box says "Paused at 0:42." Select the Kuka, press COPY, and then **CONTINUE**. The clock goes on from 0:42, and there are two Kukas to go to. The [report](I4sim-run-report) says afterwards that the floor changed at 0:42.

## The two ways on

| Button | What happens |
| --- | --- |
| CONTINUE | The paused run goes on, on the floor as it is now: same clock, same orders, same movers |
| FROM 0:00 | Your floor starts from the beginning, and the paused run is gone |

CONTINUE stands where RUN is otherwise. It keeps its name when the floor has [problems](I4sim-editor#problems-on-the-floor), because the list already names them. The run also goes on when it was paused before you pressed EDIT.

While the run is paused, movers are drawn where they stand and not at their start, and you select and drag them there. In a wide window the line with the numbers of stations and movers also counts the orders under way: those that a mover carries or is driving for. An order that still waits for a mover is not in it.

Your view stays as you left it. Only when the floor got another number of rows or columns is it fitted to the window again.

Only the floor is saved, not the run. BLUEPRINTS in the settings leaves the editor and ends the paused run.

## Which runs can go on

A run can go on when it is past 0:00, has not reached its time cap, and has no scenario. A scenario's goals name movers that you may have removed. For the other runs the editor has the ordinary RUN: every mover is back at its start, and nothing of that run is kept.

Some edits are possible on an empty floor but not under a run, such as a wall where a mover stands now. The editor [refuses those at once](I4sim-floor-change#what-is-refused), with the reason, so CONTINUE does not have to.

## What a deletion does

No order is lost when you delete a piece, but it may have to wait. So when you select a busy station or mover in a paused run, its card tells you first, in an amber box:

| You read | It means |
| --- | --- |
| Busy with an order. Delete it and the order goes to Kuka_1. | Another station takes it over |
| ... waits until a station can take it | There is one, but not at this moment |
| ... waits until you add a station for it | This was the last station that can do the next step |
| ... waits until there is a way to a station | Walls close off the others |
| Carries an order. Delete it and another mover takes it over. | The order waits for the next free mover |

With several orders the box counts them: "Delete it: 2 go to Kuka_1, 1 waits until its mover is repaired." When there are too many different answers, or too little room, it only says how many go on and how many wait.

A free piece has its ordinary card. After you deleted a busy piece that changes: every free station and mover then has a gray box, "No order now. It may still get an order of a piece you deleted." The answers are about the run as you paused it, so the editor cannot promise that nothing will come.

How the answer is found is on [what orders do when the floor changes](I4sim-floor-change-orders#what-a-deletion-will-do).

## Placing a piece under a deleted name

To the run, a piece with the same name and model [is the same piece](I4sim-floor-change#moved-and-deleted-pieces). A new piece gets the lowest free name. So when you delete `APM4220_1` and place another APM4220, the new one may be called `APM4220_1` again, and it gets the order, the counts and even the failure of the old one.

It looks like a new mover, so its card says it: "Takes over from the deleted mover. Same name, so it gets the order and the counts." A piece that you only dragged, or brought back with UNDO, does not get this text. To know the difference, each step of UNDO remembers when a name was placed.

## Who does what

```mermaid
flowchart LR
    Run["BlueprintSession:<br/>sets the run aside"] -->|EDIT| Editor["FloorEditor:<br/>shows the paused run"]
    Editor --> Draft["FloorDraft:<br/>edits that the run allows"]
    Draft --> Note["piece_note:<br/>words about a deletion"]
    Draft -->|CONTINUE| Change["changed_floor:<br/>the run on the new floor"]
    Change --> Run
```

*Takeaway:* the paused run is only read while you edit; CONTINUE makes a new run out of it.

`BlueprintSession` ([blueprint_session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control/blueprint_session.h)) keeps the run with `set_aside` and shares it, read-only, with the editor. `continue_with` carries it over to the edited floor. The words on the card are made in [piece_note.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control/piece_note.h): `note_about` turns facts into text and needs no run, and `piece_note` collects those facts from a draft.

## Invariants and contracts

- **A pause without a change is no pause.** The run is the same at every later tick as one that never stopped, and its report does not mention a change.
- **While a run is set aside, `loaded()` is false.** Whoever asks whether a factory is on the screen gets the right answer in the editor.
- **The paused run ends only on purpose:** by a successful CONTINUE, FROM 0:00 or load, or by leaving the editor. A start that fails keeps it.
- **`set_aside` returns nothing for a run that cannot go on,** and leaves that run alone. `continue_with` without a run set aside throws.
- **What the view remembers by number belongs in `ViewControl::forget_run`.** Deleting a mover shifts the numbers after it, so a trail that was kept would appear at another mover.
- **The card asks for a forecast once** per selection, change of the floor or run, never per frame, because on the largest floors it can take a tenth of a second.

## Known limits

- **Earlier deletions are not counted.** The card speaks of the orders at the piece when you paused. Orders that another deletion in the same pause sends there come on top.
- **A floor with uneven cells can count as changed.** Make it larger and then smaller again, and a rounding step may remain that you cannot see. UNDO does not have this.
- **An order that waits may wait long,** and the first moment after CONTINUE can be slow: see the [limits of a changed run](I4sim-floor-change-orders#known-limits).

## Tests

`floor_running_tests.cpp` pauses, edits and continues through the whole session, with a mouse and with fingers at phone size, and compares the result with a run that was never paused. The words of the card are in `piece_note_tests.cpp` and `piece_note_contract_tests.cpp`, some of them checked against what the run really does after CONTINUE.

```sh
ctest --preset dev -R '^kinetra_i4sim_(explain|floor_change):'
```
