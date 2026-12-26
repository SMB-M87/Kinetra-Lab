# Playing Demo

Demo has no goal and no score. You pick a scene, watch a crowd find its way, and get in between if you like: walk through it, send one of them somewhere, or stop time and look at a single step. This page tells what there is to see and how to work it.

## Table of contents

- [The thirteen scenes](#the-thirteen-scenes)
- [RUSH HOUR](#rush-hour)
- [Controls](#controls)
- [Looking into an agent](#looking-into-an-agent)
- [Rings, sparks and shaking](#rings-sparks-and-shaking)
- [On a phone](#on-a-phone)
- [From the command line](#from-the-command-line)

[Demo](Demo) · [Documentation index](Home)

## The thirteen scenes

DEMO in the launcher opens a page of cards, one per scene. If you rest on a card, the scene plays there in small. SCENARIOS in the settings panel brings you back to the cards.

![Demo's page of scenes in the launcher](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-demo-scenarios.png)

Each scene is about one problem that a crowd has:

| Scene | What happens | Try this |
| --- | --- | --- |
| Terrain | A world without an end appears around you as you walk | Click far away and watch the route |
| Gravity | Shapes fall onto ramps | Pause and go tick by tick through a collision |
| Maze | Six agents go back and forth through a labyrinth, three from each side | Click a cell on the other side |
| Doorway | Two groups need the same opening | Switch AVOIDANCE from reciprocal to legacy |
| Corridor | Two groups of six swap ends through a narrow passage | Turn PASSING on |
| Crossing | Two groups of six cross at right angles | Turn PASSING on |
| Circle | Sixteen agents all want to go to the opposite side | Watch the middle |
| Bottleneck | Sixteen agents leave a room by one narrow exit and return | Stand in the exit |
| Chaos | Forty agents each go their own way between five pillars | Follow one with the inspector |
| Fleet | Two formations of six meet head-on twice per lap | Turn FORCES on |
| Swarm | Thirty agents swarm along a figure eight with a pillar in the middle | Walk through it |
| Rally | Forty agents cross between six pillars and come back | See which gaps they choose |
| Rush Hour | Two groups keep coming in and share one gap, until a door opens | Stand in the open door |

From Maze on, a scene keeps moving without you. The ten from Maze to Rally repeat with the same agents and are called *showcases*; in Rush Hour new agents come in all the time.

You can also make a scene of your own, in a text file. [Your own scenes](Demo-scenes) shows how.

## RUSH HOUR

A wall lies across the field with one gap in it, and two groups want through from opposite sides: six from the top, ten from the bottom, each every seven seconds. After twelve seconds a door beside the gap opens, for twelve seconds. Part of the group from below goes that way, and there is room again. Then the door shuts, and everyone is back in the one gap. This goes on every 24 seconds.

Three things on the screen tell what is about to happen, and [a scene of your own](Demo-scenes-waves) with such a timetable shows them too:

- **A ring with a number.** A group will enter there. The ring runs out in the last five seconds, and the number says how many are coming.
- **The color of an agent** is that of its group.
- **An outline around a door.** Red on top of the wall means shut, green on the floor means open. A door waits to shut [until nobody stands in it](Demo-scenes-doors#a-door-never-shuts-on-somebody).

## Controls

| Input | What it does |
| --- | --- |
| WASD or the arrow keys | Walks |
| Q / E | Turns left / right; Shift with the left or right arrow does the same |
| Click on an agent | Selects it |
| Click on the ground | Sends the selected agent there; without a selection, you walk there yourself |
| Shift + click | You walk there, whatever is selected |
| Ctrl / Shift + Ctrl | Opens the settings, and pauses / opens the debug menu |
| TAB | Shows the world in the [next view](Shared-views): 2D, 2.5D or 3D |
| Wheel or pinch | In debug mode: zooms |
| Space, T, V | In debug mode: pause, one tick, slow motion |

Any key that moves or turns you ends a walk that you started with a click. If you click on a spot that is occupied, the walk goes to the nearest free place.

The keys for time work the same [in every lab](Launcher-overlays#time-controls).

GHOST CAMERA in the debug menu lets the camera fly away from you. The keys then move the camera, and a click puts you down at that spot at once. The ghost only looks: the world keeps computing around you, not around the camera.

## Looking into an agent

Select an agent, and the inspector shows what it is up to: what it is doing, where it wants to go, its route, and what pushes and pulls at it. LOCKED keeps the camera on it, unless the ghost camera is on.

![The inspector on one of Demo's agents](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/demo-agent-inspector.png)

The layers in the debug menu draw the same things in the world, for everybody. AIDS shows what the steering took into account.

![The AIDS layer in Demo](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/demo-aids.png)

The `?` button in the toolbar explains anything on screen that you point at. How that works is the same [in every lab](Labs#explain-cards); Demo's texts are on its [cards page](Demo-docs-cards).

The debug menu also has rows for the values behind the movement, such as the top speed and how far ahead an agent looks. Change one and you see the effect at once. RESET PARAMETERS puts them back.

## Rings, sparks and shaking

A click should feel like something. Send somebody off or move yourself, and a ring grows for a moment at the spot where it happened, and its color tells how it went:

- **Cyan:** you or the agent you selected is on the way. A few sparks fly at the goal.
- **Green:** you put yourself somewhere else with the ghost camera. There are more sparks, and the picture shakes.
- **Red:** it cannot be done, for example because no route leads there. There are no sparks and only a very small shake, so look at the ring.

Only the world shakes; the text stays still so that you can read it.

In calm mode there are no sparks and no shaking. The ring is still there, but it stands still, so you do not miss what your click did.

## On a phone

A stick on the left makes you walk, and two buttons, `<` and `>`, turn you while you hold them. A tap works as a click. They appear as soon as you touch the screen, as in [every lab](Shared-controls#on-screen-controls).

## From the command line

```sh
./build/kinetra_demo --scenario doorway
./build/kinetra_demo --scene my-scene.json
./build/kinetra_demo --scenario doorway --seed 7 --ticks 600 --inspect X,Y
```

- `--scenario NAME` starts one scene, with its name in lower case and a hyphen for a space: `rush-hour`. Without it you get Terrain. `kinetra` accepts the option as well.
- `--scene FILE` plays a [scene of your own](Demo-scenes).
- `--seed N` makes the run repeatable. Without it Demo draws a number itself and prints it as `World seed: N`, so you can always do the same again.
- `--ticks N --inspect X,Y` opens no window. It writes what the inspector knows of one agent, one line of JSON per tick. The two coordinates are those in the row CLI SELECTOR of the inspector. It needs `--seed`.
- `--control-port N` lets a [program](Shared-diagnostics#agent-channel) play, also without a window.
- `--data DIR` or `--data memory` keeps your settings in a folder, or keeps [nothing](Shared-saved-data).

The launcher has `--agents N` for the size of the crowd in Terrain; the default is 48.
