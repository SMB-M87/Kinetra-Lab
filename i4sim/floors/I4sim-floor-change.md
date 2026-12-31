# Changing the floor under a running factory in i4sim

A mover is halfway its route, a product waits at a station, and a wall appears in the next aisle. What should happen? The simulation can answer that: it carries a run over to a changed floor, and the factory goes on where it was. This page tells what goes along, what becomes of pieces you move or delete, and which changes are refused. It is for whoever works on the code; on the screen this is [EDIT and CONTINUE](I4sim-editor-paused-run).

## Table of contents

- [A new simulation, not a patched one](#a-new-simulation-not-a-patched-one)
- [What goes along](#what-goes-along)
- [Moved and deleted pieces](#moved-and-deleted-pieces)
- [What is refused](#what-is-refused)
- [Editing the floor of a paused run](#editing-the-floor-of-a-paused-run)
- [In the log and in a snapshot](#in-the-log-and-in-a-snapshot)
- [Invariants and contracts](#invariants-and-contracts)
- [Tests](#tests)

[What the orders do](I4sim-floor-change-orders) · [i4sim](I4sim) · [How i4sim is built](I4sim-architecture) · [The editor](I4sim-editor) · [Documentation index](Home)

## A new simulation, not a patched one

A running factory remembers much that follows from its floor: which cells are closed, where the junctions and corridors are, the routes, the crowded places. You could correct each of these in place, and one forgotten correction would show only an hour later.

So `changed_floor` ([floor_change.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/floor_change.h)) does it the other way around. It builds a fresh simulation from the wanted floor, and then carries the run over into it:

```mermaid
flowchart LR
    Old["The run"] --> Check{"Can this floor<br/>take over the run?"}
    Wanted["The wanted floor"] --> Check
    Check -->|no| Refuse["An error with the reason;<br/>the run is as it was"]
    Check -->|yes| Build["Build a new simulation<br/>of the wanted floor"]
    Build --> Carry["Carry over movers,<br/>orders, clock, chance"]
    Carry --> Plan["Plan unfinished<br/>trips again"]
```

*Takeaway:* everything that follows from the floor is made by the constructor, as for any other floor, so nothing can be left out of date.

Pieces are matched by their id and model. The ones that stay keep their order, and new ones come after them, sorted by position. So the order in which you made the edits makes no difference. When a piece goes, `CarriedPieces` translates the numbers after it.

## What goes along

**The run itself goes on:** the place of every mover, the orders and queues, the work under way at a station, the clock, the random numbers to come, the settings, broken movers, closed aisles, disruptions that are still to come, and all counts for the [report](I4sim-run-report). The next order is the one the run would have had anyway.

**Trips are planned again.** Speeds, passing plans and steering memory belong to the old floor. A mover that was under way starts from standstill at the same place. A mover that was [making way](I4sim-stalls) still goes to its bay first, and home afterwards. Sent home at once, it would drive back into the mover it made way for.

**A goal that a new wall touches moves** within its own cell. When the mover does not fit there, or the wall takes that cell, it goes home instead, or on to its station when it carries a product.

**A contact or a safety stop that goes on stays one.** Otherwise each change would raise the number of contacts without a new touch. A stall does end at the change, because the trip is new; if the mover is still stuck, it is found again and counts as a second one.

## Moved and deleted pieces

You drag a mover to another cell while it carries a product. It stands in the new cell at once, with its order, and parks there from then on. A broken mover is still broken.

A **moved or turned station** keeps its queue and its counts. A step under way there starts over at the new stop, because it cannot be done half in one place and half in another. The same goes for a step whose mover you move.

A **deleted piece** never takes an order with it: [the orders go on](I4sim-floor-change-orders). The distance and waiting of a deleted mover stay in the totals of the [report](I4sim-run-report); the counts of a deleted station go. If the piece was broken or stopped, that ends with the change, and the report still calls it by its name. A disruption that was still to come for it is dropped.

A piece is the same one when name and model are the same. Delete a mover and place one again under that name, and to the run it has moved. Another model under that name is a new piece.

## What is refused

A refusal throws `FloorChangeRefused` with the reason, a `ChangeRefusal`, and the old run is untouched. `refusal_message` turns the reason into a line for the player, such as "A mover parks there.", and `BlueprintSession` shows it for a while.

- **What the run is standing on:** a wall, or a new or moved mover, where a mover is or where it started. Only movers that stay put count. Delete or move one, and its places are free, even if [another mover parks there](I4sim-parking-demand): that one gets another place.
- **A wall on a station's stop,** or a mover without room in its new cell.
- **A smaller floor** that would cut off such a place.
- **A closed aisle:** a wall or a smaller floor that changes any of its cells. Open the aisle first. The same goes for an aisle that is still to be closed or opened.
- **Another kind of floor:** other sizes of cell, scale, queue length or time cap.
- **A run with a scenario,** in `change_floor`: its goals belong to its floor.

Everything else is allowed, also deleting the last station of a kind.

## Editing the floor of a paused run

The editor's own rules look at where movers *start*. In a paused run they stand somewhere else. So a `FloorDraft` can be given a run with `edit_run`, and then asks after every edit, UNDO and REDO whether that run could take the floor over. It asks `change_refusal`, which holds the same checks as `changed_floor`, so an edit that is accepted is not refused afterwards.

The draft is stricter at two points, because the run could not tell what you meant:

- **A smaller floor may not take a mover of the run with it.** To the run a missing mover is a deleted one, and you only wanted less room.
- **A mover that is away cannot be dragged onto its own parking place.** The floor would be the one the run has already, so the mover would stay where it is and your drag would seem to do nothing.

`standing()` gives the floor with each mover where it is at that moment, for drawing and for finding what is under the pointer. [The editor](I4sim-editor-paused-run) uses all of this between EDIT and CONTINUE.

## In the log and in a snapshot

The event log gets one `floor_changed`, with the number of pieces added, moved and removed. Just before it, at the same tick, come the ends of everything the change cuts off: stalls, passings, trips to make way, rights of way. So a reader that pairs starts with ends finds none left open.

A [snapshot](Shared-diagnostics#snapshots) of a changed run holds the list of its changes and has a version number of its own, one higher than that of an unchanged run. Both are read. (With a [planning switch](I4sim-planning#the-switches) on there is [one version for both](I4sim-changing#snapshots).) The [fingerprint](I4sim-changing#snapshots) takes the changes along only when there are any. A run that never changed is therefore the same as before, down to the last byte.

## Invariants and contracts

- **The same run, floor and tick give the same result,** whatever the order of the edits.
- **No net change, no change.** Draw a wall and erase it, and you get the same run back, without an event.
- **The old simulation stays as it was.** `changed_floor` returns another one, so you can let both go on and compare.
- **After `change_floor` or `continue_with` a reference to `simulation()` is no longer valid,** as after a load. `generation()` goes up only when something changed.
- **A disruption may have lost its target.** Its `target` is then `no_target` and `gone` holds the name, so check `Simulation::has_target` before you apply it to another run.
- **`change_refusal` does not check the floor itself.** `changed_floor` does, with `check_blueprint`.
- **A part that remembers something needs a `carry_over`.** Give a part of the simulation a member that changes during a run, and decide there whether it goes along, next to storing it for a snapshot.

## Tests

`kinetra_i4sim_floor_change` changes floors at awkward moments: in a bend, while passing, while making way, beside a closed aisle. `floor_change_orders_tests.cpp` and `floor_change_rooms_tests.cpp` follow the orders, and `floor_paused_tests.cpp` checks that what a draft accepts, the run accepts. The suite compares the counts with those of the run that was left alone, and stores and restores right after a change. `kinetra_i4sim_floor_change_soak` makes thousands of random edits on the floors that come with i4sim and checks every rule after each; it has the label `soak`.

```sh
ctest --preset dev -R '^kinetra_i4sim_floor_change:'
```
