# Seeing a lab in 2D, 2.5D or 3D

Straight from above you see best where everybody goes. At an angle you see what stands in the way. In Demo, Dotio, i4sim and Evo you can change between the two while the world runs, and nothing in that world notices. This page tells how to choose a view, what a click means when the floor is tilted, and what a developer has to do to give another lab the same choice.

## Table of contents

- [Choosing a view](#choosing-a-view)
- [What a click means](#what-a-click-means)
- [What lies where](#what-lies-where)
- [Fitting the floor again](#fitting-the-floor-again)
- [Giving a lab the views](#giving-a-lab-the-views)
- [Invariants and contracts](#invariants-and-contracts)
- [What the tests hold](#what-the-tests-hold)

[Labs](Labs) · [Documentation index](Home)

## Choosing a view

Press TAB for the next view, or choose one in the row VIEW of the [settings panel](Launcher-overlays):

- **2D** looks straight down, as on a map.
- **2.5D** looks down at an angle. What is far away stays as large as what is near.
- **3D** has perspective: what is far away is smaller, and at the top you look far ahead.

The world tips over in 0.4 seconds and goes on meanwhile. The place you look at and the zoom stay the same. In [calm mode](Shared-look#calm-mode) the view changes at once.

Each lab remembers its own view, also after a restart ([saved settings](Shared-saved-data-settings)). The first time it is 2D, and so are the small previews on the launcher's cards. On a phone you use the row. A gamepad has no button that opens the settings, so it cannot choose a view.

Reversi has no views. Skatepark is always in 3D and has [a map](Skatepark-riding#start-and-controls) under C instead.

## What a click means

In 2D a click means the spot of floor under the pointer. At an angle, something tall may stand in front of that spot. So there you point at what you see: the first thing that the line from your eye through the pointer meets, and the floor only when nothing is in the way. This goes for clicking, tapping, aiming in Dotio, and [explain mode](Shared-cards).

Two things follow from it. A click on a wall means that wall, not the floor hidden behind it. And in Dotio, aiming at the visible top of an enemy sends the shot through that enemy.

Evo's creatures are small, so a click there may miss a little. And a click there always means something, because [the menu of your hand](Evo-hand) opens beside it. It takes the first of these that fits:

```mermaid
flowchart TD
    P["Click in Evo"] --> S{"A creature's body<br/>under the pointer,<br/>or its name?"}
    S -->|yes| C["That creature"]
    S -->|no| K{"In the ring of a camp?"}
    K -->|yes| M["That camp"]
    K -->|no| N{"A creature close by, or its load<br/>or cart, with no rock, wall,<br/>gate or building in front?"}
    N -->|yes| B["That creature"]
    N -->|no| G["The ground"]
```

*Takeaway:* you choose the creature you see, and one behind a hut cannot be chosen through the hut. A camp under [a flood](Evo-hand-flood) has no ring, so near by you click the ground there; from afar its light still counts.

Dragging keeps the spot of floor under the pointer in every view. Past the edge of the window only the floor counts, so if you aim there in Dotio, you aim at a spot of floor.

## What lies where

Walls, crates, bodies, producers and huts have a height. What belongs to a body lies on its top: its rings, its arrows, its selection mark. On the floor it would be hidden, or seem to belong to a neighbor. What belongs to the floor stays on the floor: routes, trails, zones and grids. Names and numbers are drawn last, flat on the screen, so they stay readable.

The simulation knows nothing of these heights. They exist only for drawing and for pointing.

## Fitting the floor again

A tilted window shows another part of the floor than a flat one. Changing the view does not fit the world again, because then you would lose the place you were looking at. In i4sim press F after TAB. In a [replay of Dotio](Dotio-replay) use FRAME SCENE. Both fit the world in the view that is on.

In 3D the top of the window can look very far away. Demo, Dotio and Evo draw the floor up to 1,000 units from the camera.

## Giving a lab the views

The movement of the camera, the row and the key are Kinetra's; [switching between the views](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-camera-views-switch) explains them and lists what a game has to prepare. Lab adds one memory per lab and one place that follows it:

```mermaid
flowchart LR
    Key["TAB, or the row VIEW"] --> Chosen["The view you chose,<br/>saved per lab"]
    Chosen --> Guide["The guide:<br/>tips the camera over"]
    Guide -->|"view()"| Now["Drawing, pointing,<br/>explain mode"]
    Guide -->|"settled_view()"| Fit["Fitting the floor"]
```

*Takeaway:* what you see and touch follows the view of this moment; a fit looks ahead to the view in which the camera comes to rest.

1. Take the choice with `chosen_view_of(memory)`, and pass `kinetra::view_row(*chosen)` as the last argument of `settings_rows`. The row then stands first in the panel.
2. Write the card `<lab>.settings.view` ([explain cards](Shared-cards#naming-rows-and-settings)).
3. Give `Guide::frame` a `SceneCamera` made with `Guide::view()`. When time advances, that call also moves the camera towards the chosen view.
4. Draw and point with that same `Guide::view()`. Keep the heights in one header that both read; each of the four labs has a `picking.h` for that. It helps when drawing and pointing also share the list of things. In Evo, `belongings` names all that a creature carries or pulls, and `creature_at` looks through the same shapes that are drawn, so nothing is drawn that cannot be clicked.
5. Fit with `Guide::settled_view()`. With the view of this moment, a fit pressed right after TAB would suit a view on the way.

A lab that keeps a list of what is visible has one more thing to do. The view can change after the list was made, and then a strip of the world is missing for a frame. Demo therefore looks again when the guide has moved the view (`Application::see`).

## Invariants and contracts

- **One run in every view.** The same seed and the same commands give the same [fingerprint](Labs#determinism). No rule may read the view, or the size of the floor it shows. A pointer is no fixed command: the same pixel means another place in another view.
- **2D keeps its own order of drawing.** In 2D the order of the calls decides what covers what. The tilted views draw floor, solids and marks one after the other.
- **A target may jump ahead, a limit may not.** A fit may use the view the camera ends in. A limit on the zoom has to allow the view that is on as well, or the picture jumps in one frame.
- **Shapes that coincide speckle.** Give two solids that may overlap different heights, however little. Evo gives its creatures sixteen slightly different heights for that reason.
- **Look for solids only inside the window.** `SolidPicker` finds nothing outside it, and gathering what the line of sight passes there is slow.
- `Guide::take_next_view_key` reads TAB where no settings panel listens, as on Dotio's end screen and in its replays.

## What the tests hold

`kinetra_lab_guide` checks the switch and its memory, and `kinetra_menu` the row by mouse, finger and keys, and TAB during play. In each of the four labs, `picking_tests.cpp` checks what a click means (in Evo together with [`pointing_tests.cpp`](Evo-tests-window#the-three-views)) and `scene_view_tests.cpp` what is drawn: the top of a body has its color where a click picks it, one seed gives one run in every view, and a visit to the other views leaves the 2D picture exactly as it was. The three views to test in, and the pixel of a drawn top, come from `scene_views.h` ([helpers for tests](Shared-code#helpers-for-tests)).

A test that compares exact pixels in a tilted view first calls `runtime.renderer().smooth_edges(false)`, because the engine blends the edges there.
