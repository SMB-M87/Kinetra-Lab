# Dotio: staying alive in an endless maze

Dotio is a survival game. You walk through a maze that never ends while enemies with bows look for you, and you try to stay alive as long as you can. The enemies are what makes it interesting: they lose you, give up, hide to reload, come back, or run straight at you when they have nothing left to lose. This page walks you through the game, from what you see on the screen to the code behind it.

![Dotio: the player walks the maze while enemies wander, attack and pursue](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/dotio-clip.gif)

## Table of contents

- [Start](#start)
- [Controls](#controls)
- [On screen](#on-screen)
- [AI states](#ai-states)
- [Combat and difficulty](#combat-and-difficulty)
- [Pursuit search](#pursuit-search)
- [The maze](#the-maze)
- [When you die](#when-you-die)
- [A frame and its ticks](#a-frame-and-its-ticks)
- [An agent that plays](#an-agent-that-plays)
- [Structure](#structure)
- [Tests](#tests)
- [Provenance](#provenance)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages:

- The game: [Playing Dotio](Dotio-playing) · [The map](Dotio-map) · [Bars, help and sound](Dotio-hud) · [How an enemy decides](Dotio-enemies) · [Combat and difficulty](Dotio-combat) · [Elites and the hunter](Dotio-hunter) · [Gifts, cages and allies](Dotio-gifts) · [When you die](Dotio-rounds) · [The killcam](Dotio-killcam) · [Watching a run again](Dotio-replay) · [The ghost of your best run](Dotio-ghost)
- How it works: [The endless maze](Dotio-maze) · [Moving through the maze](Dotio-movement) · [Hunting as a group](Dotio-pursuit) · [One seed, one run](Dotio-ticks) · [Changing Dotio](Dotio-code) · [Tests](Dotio-tests)
- Programs that play: [An agent that plays Dotio](Dotio-agent) · [Steering Dotio from a program](Dotio-agent-channel) · [Training the agent](Dotio-agent-training)

## Start

Open the launcher, choose DOTIO and pick one of four cards: EASY, MEDIUM, HARD or LEGENDARY. The round begins at once. Without the launcher, `kinetra_dotio --difficulty hard` does the same, and `--seed 42` chooses which maze you get.

[Playing Dotio](Dotio-playing) has the options, and the [quick start](Project-overview#quick-start) shows how to build it.

## Controls

Walk with WASD or the arrow keys. Hold the left mouse button to shoot at the pointer. M opens the map, and SETTINGS or Ctrl pauses. On a touch screen two sticks appear: the left one walks, the right one shoots.

All keys, and those for looking inside the game, are in [Playing Dotio](Dotio-playing#keyboard-and-mouse).

## On screen

You are the violet dot. Three bars show your health, your mana and how fast your shots fly. At the top right a [small map](Dotio-map) shows the part of the maze you have already seen. If something is in your way, drag it elsewhere.

If you do not know what something is, press `?` and point at it: everything on screen has [a card that explains it](Dotio-hud#asking-what-something-is).

## AI states

An enemy does not know where you are until it sees you. What it does then depends on how it is doing:

```mermaid
stateDiagram-v2
    [*] --> Wander
    Wander --> Attack: sees you
    Attack --> Pursue: loses sight
    Attack --> Recover: bow is empty
    Attack --> Kamikaze: one hit left
    Pursue --> Attack: sees you
    Pursue --> Wander: gives up
    Recover --> Pursue: reloaded
    Recover --> Kamikaze: nowhere to hide,<br/>one hit left
```

*Takeaway:* breaking its line of sight is your best weapon, and an enemy with one hit left is the most dangerous one.

In normal play all enemies look the same, except a kamikaze, an elite and [the hunter](Dotio-hunter), which comes for you every few minutes. In debug mode each state has a color and a sign. [How an enemy decides](Dotio-enemies) follows one enemy through its life and explains when it hides and when it charges. [Moving through the maze](Dotio-movement) tells how it gets there without walking into walls.

## Combat and difficulty

Shooting costs mana, and mana comes back slowly, so you cannot hold the button for ever. [Gifts](Dotio-gifts) in dead ends and from fallen enemies fill you up sooner. Killing an enemy gives you some health. An enemy that is reloading gives the most, and you can even take it by walking into it.

The difficulties change the enemies: how many there are, how fast they are, how well they aim and how many hits they take. You and the maze stay the same. [Combat and difficulty](Dotio-combat) has the numbers.

## Pursuit search

Normally each enemy chases you along its own shortest route. That puts them in a row behind you, and a row is easy to outrun. Dotio can also let the nearest enemies think ahead together, like a chess program, so that one of them goes around and meets you.

This is off by default; the row STRENGTH in the debug menu turns it on. [Hunting as a group](Dotio-pursuit) shows how it works.

## The maze

The maze is not stored anywhere. It is computed just ahead of you, and always the same way for the same seed. Only a square around you exists in memory, and it moves along when you walk. Come back to a place and the walls stand where they stood, but the enemies have changed. Its dead ends are worth the walk: each holds [a gift or a caged ally](Dotio-gifts).

[The endless maze](Dotio-maze) tells how two pieces that know nothing of each other still fit together.

## When you die

The world slows down and stops, and a card tells what hit you and how long you lasted. Beside it, a [killcam](Dotio-killcam) plays your last five seconds again. The longest round per difficulty is your record. Play again and you get the same maze, unless you ask for another; in the maze of your record its [ghost](Dotio-ghost) plays beside you.

[When you die](Dotio-rounds) tells which rounds count. And if you want to see more than five seconds, [watch the whole run again](Dotio-replay), faster, slower or from above.

## A frame and its ticks

The world moves in fixed steps of a sixtieth of a second, however many pictures your screen shows. In each step everything has its place: first you move, then your shot, then the enemies, then everything that flies. Every third step the enemies look and decide.

The same seed and the same input therefore always give exactly the same round. The killcam, the replays and most of the tests are built on that. [One seed, one run](Dotio-ticks) tells what it takes.

## An agent that plays

Dotio can be played by a program too, without a window: it sends lines such as `go 0.6 -0.8` and asks what there is to see. There is a [ready-made player](Dotio-agent) that way. It gets far on EASY and MEDIUM, but on LEGENDARY it usually lasts [about half a minute](Dotio-agent#how-far-it-gets). A slower player that [tries its moves first](Dotio-agent#looking-ahead) gets much further there.

If you want to write your own, begin with [steering Dotio from a program](Dotio-agent-channel).

## Structure

The game and the screen are kept apart. The rules, the *logic*, run without a window. That is why a test or the agent can play hundreds of rounds in a short time.

```mermaid
flowchart LR
    Screen["Screen:<br/>keys, drawing, sound, files"] --> Logic
    Agent["Agent player"] --> Logic
    Tests["Tests and experiments"] --> Logic
    Logic["Logic:<br/>maze, enemies, combat"] --> Sim["Kinetra Simulation:<br/>bodies, routes, time"]
    Screen --> Runtime["Kinetra Runtime:<br/>window, drawing"]
```

*Takeaway:* everything uses the logic, and the logic does not know who is using it.

What an enemy *is* belongs to Dotio: when it flees, what a hit costs, how the maze looks. How a body bumps into a wall or how the shortest route is found comes from [Kinetra](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture), the engine under all the labs. [Changing Dotio](Dotio-code) shows the parts, the folders and where to begin.

## Tests

[Dotio tests](Dotio-tests) lists what is checked and how to run it. Whether a change makes the enemies *better* is measured with [experiments](Dotio-tests-experiments) that play many rounds and compare them.

## Provenance

The rules of the game come from the independent Dotio repository, which came before Kinetra, and they keep the attribution to its author. That project had no license; Lab's [MIT license](https://github.com/SMB-M87/Kinetra-Lab/blob/main/LICENSE) applies here.

What belonged to its Windows program was not taken along: the window, the drawing with Direct2D, the input and the threads. The way enemies find their routes and hiding places was replaced by Kinetra's, and all chance now comes from one seed. The [design of that change](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring) tells more.
