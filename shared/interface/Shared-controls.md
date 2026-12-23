# Playing the labs by mouse, gamepad or touch

The labs are played with a keyboard and mouse, with a gamepad, or with fingers on a phone. In three of them you steer someone; in two others you only look around and click; and Reversi is a board on which you press a square. This page explains what that means for the controls, and what a developer has to keep in mind when adding one.

## Table of contents

- [Who has a move stick](#who-has-a-move-stick)
- [On-screen controls](#on-screen-controls)
- [One button that clicks and drags](#one-button-that-clicks-and-drags)
- [Where the keys are dropped](#where-the-keys-are-dropped)
- [What the tests hold](#what-the-tests-hold)

[Labs](Labs) · [Documentation index](Home)

## Who has a move stick

In Demo, Dotio and Skatepark there is someone to steer. WASD, the arrow keys and a gamepad do that, and on a phone there is a stick. In [Skatepark](Skatepark-riding#start-and-controls) left and right are the rider's own, not those of the screen.

In Evo and i4sim nobody is steered. Keys that move the camera would suggest otherwise, so there the camera moves only by dragging: with the left mouse button, or with a finger. Those two are called *pointer-only* labs. The launcher itself keeps its keys and gamepad everywhere.

Reversi has no camera to move, so it needs neither. A click or a tap places a disc, and no sticks or buttons appear at a touch.

Not every key is gone in a pointer-only lab. TAB, the wheel, pinching, Space, T and V for time, the lab's own letter and number keys, Ctrl and Enter all still work. Only the fourteen keys that steer are left out: WASD, the arrows and the six of the gamepad.

## On-screen controls

The controls appear at the first touch and stay until you use a key or the mouse again. That way a laptop with a touch screen shows them only when they are of use. Each lab lists its own sticks and buttons in its controls table.

One detail is easy to get wrong. If you type a number in the debug menu, the menu takes that key and the world never sees it. It must still count as "a key was used", or the controls stay on the screen while you type. So a lab gives its controls two inputs: what is left for the world, and everything that came in this frame (`controls_.read`). Text from a phone's own keyboard counts as well.

The controls take the bottom corners, where the statistics normally stand: at the left in Demo and i4sim, at the right in Dotio. While the controls show, the strip makes way. In Demo it stands between them, starting just past the left control instead of centered, so that its left edge holds still when a number gains a digit. In Dotio it moves above the sticks. In both it wraps onto more lines when the room is narrow. i4sim's controls have no button in the way, so its strip keeps the full width.

Some things still need a mouse and keyboard: opening the debug menu with Shift+Ctrl, the time keys, typing a value into a row, and the inspector. In Evo the DEBUG MODE row, the DEBUG button and the rows of the debug menu do take a tap, so you can pause and step there by touch. The other labs use the same panels, but only Evo's tests check it.

## One button that clicks and drags

In a pointer-only lab the left button does two things: a click selects, a drag moves the camera. At the moment you press, the lab cannot know which it will be. So it waits.

```mermaid
flowchart LR
    W["Input of the window"] -->|steering keys taken out| S["Evo or i4sim"]
    S --> P["Panels, settings,<br/>debug menu"]
    S --> R["Left button goes down"]
    R -->|hardly moved, then released| C["Click: select,<br/>follow, inspect"]
    R -->|moved further| M["Drag: move the camera"]
```

*Takeaway:* a click happens at the release, not at the press, and a press that has become a drag selects nothing.

Where a drag *began* decides what it does. In Evo it moves the camera when it began on the meadow; in i4sim when it did not begin on a panel.

This gives one trap for whoever adds a panel. Kinetra's panels act when the button goes down, but the world's click comes when it goes up. Close a panel by its X, and by the time you release the button there is world under the pointer, which would then be clicked. A session must therefore forget the drag as soon as one of its panels has taken the press (it clears `Actions::drag_from`). Evo does that in `on_chrome` and i4sim in `on_panel`; add your panel there.

## Where the keys are dropped

The steering keys are taken out once, at the door of the session, before anything else reads the input (`kinetra_lab::pointer_only` in [input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h)). It would not be enough to leave them out of the lab's own key bindings, because Kinetra's panels read the arrows and the gamepad themselves. Filtering first means that no panel of the lab ever sees them. There is one exception, in both labs: while the settings panel is open, it gets every key, so you can walk through the rows with the arrows. The camera still gets none of them.

Two screens that can appear over a lab are the launcher's and keep the gamepad: the notice that MY DATA shows, and the wait for a file to import.

Which key does what is written as *actions* rather than keys. A lab says "pause", and one table says that pause is Space. The actions that all labs share are in the same `input.h`; each lab adds its own. The browser keeps Escape and the function keys for itself, so no lab binds an action to them, and the web page has the same keys as the desktop. TAB is not in that table: it comes with the row VIEW and goes to the [next view](Shared-views). Opposite move keys cancel out, and a diagonal is not shortened to the length of a straight step: a lab that wants that does it itself.

## What the tests hold

Each pointer-only lab checks that no arrow, letter or gamepad button moves its camera, and that no card or setting mentions them. Demo and Dotio check the opposite: that their keys and gamepad still reach the game. A test of the shared code checks the filter itself.
