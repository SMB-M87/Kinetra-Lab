# Demo: a playground for crowds

Demo is a playground for crowds. You walk through a world full of little figures who all want to go somewhere, and watch how they get past each other, through a doorway, around a pillar, in formation. Everything you see is done by the engine underneath, Kinetra, so Demo is also the place to see what that engine can do.

![Demo: the player walks among physics agents](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/demo-clip.gif)

## Table of contents

- [Start](#start)
- [Scenarios](#scenarios)
- [Controls](#controls)
- [On screen](#on-screen)
- [Scene files](#scene-files)
- [The agents](#the-agents)
- [An endless world](#an-endless-world)
- [One tick](#one-tick)
- [What is Demo's own](#what-is-demos-own)
- [Tests](#tests)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages:

- To play: [Playing Demo](Demo-playing) · [Your own scenes](Demo-scenes)
- How it works: [What the agents do](Demo-agents) · [A world that follows the player](Demo-streaming) · [One tick of Demo](Demo-tick)
- The code: [How Demo is built](Demo-architecture) · [Changing Demo](Demo-changing) · [Demo's tests](Demo-tests) · [Cards](Demo-docs-cards)

## Start

Choose DEMO in the [launcher](Launcher), or start it directly:

```sh
./build/kinetra_demo
./build/kinetra_demo --scenario doorway
```

The [quick start](Project-overview#quick-start) tells how to build.

## Scenarios

There are thirteen scenes. In **Terrain** you explore a world without an end. In **Gravity** shapes fall onto ramps. Ten others each show one problem of a crowd, over and over: a labyrinth, a doorway, a narrow corridor, a crossing, a circle in which everybody wants to go to the other side, a room with one exit, chaos, two formations that meet head-on, a swarm, and a crowd that crosses between pillars. In **Rush Hour** groups come in on a timetable, and a door opens and shuts.

[Playing Demo](Demo-playing#the-thirteen-scenes) lists them, each with something to try.

## Controls

Walk with WASD or the arrow keys, and turn with `Q` and `E`. Click on the ground to walk there. Click on an agent to select it, and then on the ground to send it there instead. Shift and a click always moves you. On a phone there is a stick for walking, two buttons for turning, and a tap for a click. [All controls](Demo-playing#controls) are on the page about playing.

## On screen

Select an agent and the inspector tells what it is doing and where it wants to go. The debug menu draws routes and forces over the world, and lets you change the values behind the steering while the crowd walks. The `?` button explains whatever you point at. More on [looking into an agent](Demo-playing#looking-into-an-agent).

When you click, a ring marks the spot: cyan or green when it worked, red when it did not.

## Scene files

A scene is a list of walls, agents and what they should do. You can write one yourself in a text editor and play it at once, without building anything:

```sh
./build/kinetra_demo --scene my-scene.json
```

If something is wrong with the file, the program lists every problem with its place. [Your own scenes](Demo-scenes) has an example to start from and all fields.

## The agents

An agent has three moods. It *wanders* around its home, it *travels* to a goal, or it *holds*, standing still until it gets a new one. For a goal it plans a route around the walls. For the others it steers: two agents that meet each go a little aside and count on the other to do the same.

It does not always work. Demo is no promise that nobody ever touches. In a dense crowd agents bump into each other, and someone may not arrive at all; after 20 seconds it gives up. [What the agents do](Demo-agents) explains the moods and the scripts that keep the scenes going.

## An endless world

Terrain is made while you walk. Only the part around you exists, and what you leave behind is forgotten. If you come back, the same rocks are there again, because they are computed from the seed and the place. Near you everybody is awake; a bit further they stand still, asleep, until you come closer. [A world that follows the player](Demo-streaming) shows how, and what has to happen when you walk very far.

## One tick

Demo moves its world in steps, 120 per second. In each step a picture is taken of everybody, all agents decide by that same picture, and then all move at once. So it makes no difference who is first in the list. The same seed with the same commands gives the same run, which is why a strange event can be played again and looked at. [One tick of Demo](Demo-tick) goes through it step by step.

## What is Demo's own

Kinetra supplies the machinery: collisions, routes, steering, passing, the clock, the window. Demo decides what to do with it: what the terrain looks like, how many agents live there, when they give up, what a click does, and which values can be changed.

| Kinetra | Demo |
| --- | --- |
| Finds a route | Decides where to go, and when to plan again |
| Avoids others, by steering | Chooses how, and how much distance to keep |
| Keeps track of pieces of an endless world | Decides what is in such a piece |
| Moves bodies and resolves collisions | Decides who is awake |
| Offers a debug menu | Decides which rows are in it |

If you want to use Kinetra for something of your own, [how Demo is built](Demo-architecture) shows how the pieces fit together. To add something to Demo itself, read [changing Demo](Demo-changing); it also lists what does not work well yet.

## Tests

Nearly everything is tested without a window: single rules, whole scenes that may not change unnoticed, and scenes that are turned or moved and should then go the same way. Whether the crowd gets *better* is measured with experiments of hundreds of runs. [Demo's tests](Demo-tests) tells how to run them and what the latest results are.
