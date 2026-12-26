# The BUILD screen of Skatepark

You ride through the park and think: a ramp should stand here. Press B, put it there, press B again and ride over it. This page tells how to work with that screen, what it says when a part does not fit, where your ride goes on afterwards, and how the park changes under it without a pause.

## Table of contents

- [Try it](#try-it)
- [The controls](#the-controls)
- [Choosing and placing a part](#choosing-and-placing-a-part)
- [When a place is refused](#when-a-place-is-refused)
- [The start](#the-start)
- [Riding on](#riding-on)
- [How full a park can be](#how-full-a-park-can-be)
- [How a change reaches the ride](#how-a-change-reaches-the-ride)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [The rules of building](Skatepark-building) · [Keeping your parks](Skatepark-parks) · [Documentation index](Home)

## Try it

Start [a ride](Skatepark-riding#start-and-controls) and press B, or the BUILD button at the top right. A see-through kicker lies in front of your board. Move the mouse until it is blue, click, and press B to ride over it. If a park [you did not save last time](Skatepark-parks#after-closing-without-saving) is still waiting, B first asks what to do with it.

## The controls

| What | Keyboard and mouse | Controller | Touch |
| --- | --- | --- | --- |
| Open BUILD | B | Down with A and B, on the ground | BUILD |
| Back to the ride | B | RIDE | RIDE |
| Move the part | Mouse, W A S D or arrows | Stick or direction pad | Drag anywhere on the park |
| Choose a part | Q and E | The upper row of buttons | Tap it; `<` and `>` show more |
| Place it, or put it down | Click, Space or Enter | A | PLACE |
| Turn it 45° | R or T | TURN | TURN |
| Remove | G or Backspace | REMOVE | REMOVE |
| Undo | U | UNDO | UNDO |
| Turn the view 45° | C | VIEW | VIEW |
| Zoom | V or the wheel | ZOOM | ZOOM or pinch |
| Slide the view | Drag with the right button | | |
| [Your parks](Skatepark-parks) | P | PARKS | PARKS |

On a controller B moves between the park and the buttons. There the stick chooses and A presses. Tab does the same on a keyboard. The mouse can press every button too; a button then acts on the last place where the pointer rested, not on what it passed on its way.

On a phone the part moves along with your finger from wherever you start, so your finger does not cover it.

## Choosing and placing a part

The upper row begins with MOVE. After it come fifteen parts, each in one size, from a kicker to a bowl and a piece of asphalt of 10 by 10 m. The part you hold is **blue where it fits and red where it does not**. It moves on a grid of half a metre.

**MOVE** changes what already stands there. Point at a part and it lights up yellow, with everything that stands on it. Click to pick it up, turn it if you like, and click again to put it down. TURN and REMOVE also work on a part you only point at. What stands on a part [goes along](Skatepark-building#what-goes-along).

While you hold a new part, REMOVE takes away the part that is in its way, or the one you point at. Flat ground goes only with MOVE, so you do not lose the floor by accident. The grass cannot be picked up or removed.

UNDO takes back one change at a time, up to the moment you opened this park. Riding in between does not clear it.

## When a place is refused

The strip above the buttons says why in words, such as "Not here: ledge and bank take the same place." The part that is in the way turns red as well. Pressing PLACE then changes nothing. All reasons are in [why a place is refused](Skatepark-building#why-a-place-is-refused).

## The start

An orange flag marks where a ride begins. You cannot put it somewhere yourself. It moves only when it must: when its floor goes, or when something comes to stand within half a metre. It then goes to the nearest level place that is not on grass, and the strip says so. As soon as the old place is free again, for example after UNDO, the flag returns to it.

## Riding on

RIDE takes you back to where you were, at the speed you had. You begin at the flag instead in two cases:

- Something changed within about half a metre of you, from the wheels to head height. Otherwise you could end up inside concrete.
- You were lying on the ground, and the park has changed.

If you were crouching when BUILD opened, you stand up, so letting go of the button does not make you jump.

## How full a park can be

A phone can draw only so much, so a park has two limits: **200 parts and 124,000 triangles**. The strip shows how full the park is, by whichever limit is closer. A bowl costs far more triangles than a ledge, and a part that stands on another costs more than on the ground, because its underside is drawn too. So in a nearly full park a kicker may fit on the ground and not on a platform. You then read "the park is full", also when you move a part that is already there.

The count is that of the park as it would become, so a park you build here can always be opened again.

The second number is what is left of [the budget of one frame](Skatepark-look-speed#the-budget), 150,000 triangles, after the trees and houses, one rider and the part in your hand. While you build, the trees and houses are gone. They return with RIDE, around the park as it then is.

## How a change reaches the ride

Building everything again for one ledge would stop the picture for a moment. So a change replaces only what differs:

```mermaid
flowchart LR
    Press["A press"] --> Builder["Builder: is it allowed?<br/>the new list of parts"]
    Builder --> Compare["park_change: which<br/>parts stayed the same?"]
    Compare --> Solids["change_scene: new solids<br/>for the other parts"]
    Compare --> Meshes["ParkModel::change: new<br/>meshes for the other parts"]
    Solids --> Frame["The same frame"]
    Meshes --> Frame
```

*Takeaway:* what you see and what the wheels touch change together, and only where something changed.

`BuiltPark::change` does these steps, and `BuildMode` ([build_mode.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/build_mode.h)) turns keys, mouse and fingers into them. The [soft shade under edges](Skatepark-look#light-and-shadow) follows over the next frames, only for what stands near the change.

`nearest_start` finds the place for the flag, and `ride_on` decides whether the ride goes on. Both are in [park_change.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_change.h), in the logic, without a window.

## Invariants and contracts

- **A changed park equals a new one.** After any row of changes the solids and meshes are those of a park built from the same list at once.
- **BUILD has no rules of its own for where a part may stand.** It asks the `Builder`. Only the limit on triangles is checked here, in `BuildMode::ask`, because only the drawing knows that number. It counts the parts that change, each in its own axes, and takes the rest from the park that is drawn.
- **BUILD does not open on a park with a problem.** `BuildMode::enter` then returns false.
- **Open and close without a change, and the ride is exactly as it was,** except that a crouching rider stands.

## Known limits

- **One size for each part.** The [park file](Skatepark-park-file) can hold other sizes, and a part of another size can be moved, turned and removed here.
- **A controller cannot open BUILD during a trick,** because the same buttons do the trick.
- **Some parts fit nowhere in a turn of 45°.** That comes from [the grid](Skatepark-building#known-limits).

## Tests

`build_screen_tests.cpp` does everything on this page by keys, controller, mouse and finger, without a window. `park_change_tests.cpp` compares changed parks with new ones and tries the start and the riding on.

```sh
ctest --preset dev -R '^kinetra_skatepark(_play)?:'
```
