# Building a skatepark

Whoever builds a park puts a ramp down, drags it a little, turns it, throws it away and wants it back. This page tells what happens to the rest of the park at each of those steps, and why a place is sometimes refused. It is about the rules behind building: the program has no screen for it.

## Table of contents

- [Ask first, then do](#ask-first-then-do)
- [Finding the height](#finding-the-height)
- [What goes along](#what-goes-along)
- [Why a place is refused](#why-a-place-is-refused)
- [Undo](#undo)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)

[Skatepark](Skatepark) · [Documentation index](Home)

## Ask first, then do

While you drag a part, you want to see where it would land before you let go. So every step comes in two forms. `try_place`, `try_move` and `try_turn` change nothing and tell what would happen. `place`, `move` and `turn` give the same answer, and carry it out when it is allowed.

The answer is an `Attempt`. It holds the parts as they would stand, their numbers in the park, and, when the place is refused, the reason and the part that is in the way. A refused attempt still holds the parts, so a screen can draw them see-through where they cannot go.

The type that does this is the `Builder` in [builder.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/builder.h). It keeps one park and has no rules of its own for what may stand where. It asks [`park_problems`](Skatepark#what-may-stand-where), so a park built by hand and a park from a file obey the same rules.

A new part lands with its middle on a grid of half a metre. A part that is already there moves by whole steps of that grid, so one that stood off the grid keeps its offset and can always go back to its own place. A turn is 45°.

## Finding the height

A pointer gives a place on the floor and no height. Put a rail down where a platform stands, and you mean on top of it. The builder therefore works out the height itself:

```mermaid
flowchart TD
    Start["A part at a place"] --> Heights["List the tops below it<br/>that may carry it, highest first,<br/>and the ground last"]
    Heights --> Try["Stand it on the next height"]
    Try --> Good{"Any problem?"}
    Good -->|no| Allowed["Allowed at this height"]
    Good -->|yes| More{"Another height?"}
    More -->|yes| Try
    More -->|no| Refused["Refused, with the reason<br/>of the highest height"]
```

*Takeaway:* the highest place that works wins, and a refusal speaks about the highest place that was tried.

Platforms and pads may carry anything. A bank or stairs may carry only a down rail or a down ledge.

The reason comes from the highest place because that is the one you were aiming at. A ledge that is half on a platform "hangs over the edge of the platform". On the ground it would be inside that platform, but "take the same place" would puzzle you.

## What goes along

Drag a platform with a rail on it, and you expect the rail to stay on it. So what stands on a part goes with it:

- **Move:** everything on it shifts by the same distance, also up or down when the part finds another height.
- **Turn:** everything on it turns around the middle of the part.
- **Remove:** everything on it goes too, in one step. Otherwise it would be left in the air.

This holds for a whole stack: a rail on a pad on a platform follows the platform. A part that can also stand without the moved one stays where it is, because it loses nothing. If one of the parts that go along does not fit at the new place, the whole step is refused.

`together(part)` gives the numbers of all parts that go along, the part itself included. A screen can use it to show beforehand what a removal takes away.

## Why a place is refused

| Reason | What is wrong |
| --- | --- |
| "ledge and bank take the same place" | Two parts are inside each other |
| "ledge hangs over the edge of the platform" | Part of its foot has nothing under it |
| "round rail does not follow the bank" | A down rail or down ledge is shifted, turned, longer or shorter than the slope it starts on |
| "down ledge ends in the air" | Its lower end reaches neither a slope nor the ground |
| "down rail ends under the ground" | It goes down further than the floor it starts on is high |
| "platform stands outside the park" | The place is too far away |
| "square rail cannot be built in these sizes" | Each size is allowed, but together they give no shape |
| "the park is full: it holds at most 200 parts" | There is no room for one more; the parts that are there can still move |

The rules behind the first four are in [What may stand where](Skatepark#what-may-stand-where). A size outside its limits is refused as well, before anything else is looked at.

## Undo

`undo` takes back the last step, and can be repeated until the park is as the builder got it. One step is one thing you did: when a platform goes with three rails on it, one undo brings all four back.

A step keeps only the parts it changed, as they were before, and their numbers. That makes undo exact, and small in a long session. A refused step, or a move to the place where the part already was, leaves nothing to undo.

## Invariants and contracts

- **The park in a `Builder` never has a problem.** Its constructor throws on a park for which `park_problems` finds one, so check a park from outside first.
- **Numbers shift after a removal.** A part is known by its place in the list, and those after a removed part move down.
- **A new part has the number that comes next.** In the answer to `try_place` that is the size of the park.
- **A number that is not in the park throws.** It is a mistake in the program and not a refusal.
- **Ground and grass are parts like any other.** The builder lets them move and go, also from under what stands on them. Whoever uses it has to protect them.

## Known limits

- **At a turn of 45°** some parts fit nowhere on the grid. A down rail of 2 m on a bank of 2 m with a deck of 1 m needs its middle between two grid places. Put the rail on while the bank is straight, then turn the bank.
- **Off the grid stays off the grid.** A part carried along in a turn of 45° can end up between two grid places, and then no longer stands flush with parts that are on the grid. Remove it and place it again.
- **Grass can hide a part.** Where the grass is higher than the foot of a part, the place is still allowed.
