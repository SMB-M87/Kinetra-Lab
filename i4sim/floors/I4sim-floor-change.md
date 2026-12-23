# Changing the floor under a running factory in i4sim

A mover is halfway its route, a product waits at a station, and a wall appears in the next aisle. What should happen? The simulation can answer that: it carries a run over to a changed floor, and the factory goes on where it was. This page tells what goes along, what starts anew, and which changes are refused. It is for whoever works on the code, because no button does this: [EDIT](I4sim-editor#run-look-change-again) in a run starts the floor again from the beginning.

## Table of contents

- [A new simulation, not a patched one](#a-new-simulation-not-a-patched-one)
- [What goes along](#what-goes-along)
- [What is refused](#what-is-refused)
- [In the log and in a snapshot](#in-the-log-and-in-a-snapshot)
- [Invariants and contracts](#invariants-and-contracts)
- [Tests](#tests)

[i4sim](I4sim) · [How i4sim is built](I4sim-architecture) · [The editor](I4sim-editor) · [Documentation index](Home)

## A new simulation, not a patched one

A running factory remembers much that follows from its floor: which cells are closed, where the junctions and corridors are, the routes, the crowded places. To add a wall you could correct each of these in place, and one forgotten correction would show only an hour later.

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

Pieces are matched by their id. The ones that were there keep their number, and new ones come after them, sorted by position. So orders and queues need no translation, and the order in which you drew the new pieces makes no difference.

## What goes along

**The run itself goes on:** the place of every mover, the orders and queues, the work under way at a station, the clock, the random numbers to come, the settings, broken movers, closed aisles, disruptions that are still to come, and all counts for the [report](I4sim-run-report). The next order is the one the run would have had anyway.

**Trips are planned again.** Speeds, passing plans and steering memory belong to the old floor. A mover that was under way starts from standstill at the same place. A mover that was [making way](I4sim-stalls) still goes to its bay first, and home afterwards. Sent home at once, it would drive back into the mover it made way for.

**A goal that a new wall touches moves** within its own cell. When the mover does not fit there, or the wall takes that cell, it goes home instead, or on to its station when it carries a product.

**A contact or a safety stop that goes on stays one.** Otherwise each change would raise the number of contacts without a new touch. A stall does end at the change, because the trip is new; if the mover is still stuck, it is found again and counts as a second one.

## What is refused

A refusal throws `std::invalid_argument` with a sentence, and the old run is untouched. `BlueprintSession::change_floor` shows that sentence on the screen for a while.

- **What the run is standing on:** a wall or a new mover where a mover is or parks, and a wall on a station's stop.
- **A closed aisle:** a wall added or removed that changes any of its cells. Open the aisle first. The same goes for an aisle that is still to be closed or opened.
- **Another kind of floor:** other sizes of cell, scale, queue length or time cap.
- **What is not supported yet:** moving, turning or deleting a station or a mover, and a smaller floor.
- **A run with a scenario,** in `change_floor`: its goals belong to its floor.

What is left are walls that come and go, more room, and added stations and movers.

## In the log and in a snapshot

The event log gets one `floor_changed`, with the number of pieces added and removed. Just before it, at the same tick, come the ends of everything the change cuts off: stalls, passings, trips to make way, rights of way. So a reader that pairs starts with ends finds none left open.

A [snapshot](Shared-diagnostics#snapshots) of a changed run holds the list of its changes and has a version number of its own, one higher than that of an unchanged run. Both are read. The [fingerprint](I4sim-changing#snapshots) takes the changes along only when there are any. A run that never changed is therefore the same as before, down to the last byte.

## Invariants and contracts

- **The same run, floor and tick give the same result,** whatever the order of the edits.
- **No net change, no change.** Draw a wall and erase it, and you get the same run back, without an event.
- **The old simulation stays as it was.** `changed_floor` returns another one, so you can let both go on and compare.
- **After `change_floor` a reference to `simulation()` is no longer valid,** as after a load. `generation()` goes up only when something changed.
- **A part that remembers something needs a `carry_over`.** Give a part of the simulation a member that changes during a run, and decide there whether it goes along, next to storing it for a snapshot.

## Tests

`kinetra_i4sim_floor_change` changes floors at awkward moments: in a bend, while passing, while making way, beside a closed aisle. It compares the counts with those of the run that was left alone, and stores and restores right after a change. `kinetra_i4sim_floor_change_soak` makes thousands of random edits on the floors that come with i4sim and checks every rule after each; it has the label `soak`.

```sh
ctest --preset dev -R '^kinetra_i4sim_floor_change:'
```
