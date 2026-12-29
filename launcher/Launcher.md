# The launcher: one program that starts every lab

Start one program, see a picture of each lab, pick one and play. That is the launcher: the front door of Kinetra-Lab, on the desktop and in the browser. When you are done with a lab it brings you back, and you pick the next without starting anything anew.

![The first page of the launcher: four of the six labs as picture cards](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher.png)

## Table of contents

- [How it works](#how-it-works)
- [What is on each page](#what-is-on-each-page)
- [Cards that play](#cards-that-play)
- [When nobody is there](#when-nobody-is-there)
- [Leaving a lab](#leaving-a-lab)
- [One lab on its own](#one-lab-on-its-own)
- [Tests](#tests)

[Parent guide](Project-overview) · [Documentation index](Home)

Subpages: [Launcher options](Launcher-options) · [Scenes and data](Launcher-files) · [Launcher code](Launcher-code)

## How it works

Run `./build/kinetra`. The menu shows a card for each lab: Demo, Dotio, i4sim, Evo, Reversi and Skatepark. Four cards fit on the screen; `<` and `>` turn to the rest, so Reversi and Skatepark are behind `>`. Move the pointer over a card, or go to it with the arrow keys or a gamepad, and it grows and tells what it is. A click or Enter opens it.

A lab's card opens a second page, with a card for each way to play that lab. Pick one there and it starts. There is never a third page.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Labs
    Labs --> Choices: a lab's card
    Choices --> Labs: LAUNCHER or M
    Choices --> Playing: a card
    Playing --> Choices: SCENARIOS, DIFFICULTY,<br/>BLUEPRINTS, HABITATS<br/>or OPPONENTS
    Playing --> [*]: EXIT
    Labs --> [*]: EXIT
```

*Takeaway:* two pages, then you play. The first button of a lab's settings brings you back to the page you came from, with your last choice selected. Skatepark has one card, so its button goes straight to the labs.

Every start makes a fresh world. Go back to the menu and the run you left is gone; the launcher keeps no paused game in the background.

At the start the launcher draws a random *seed*, the number that all chance in a world follows from, and prints it. Start with `--seed` and that number, and you get the same worlds again ([launcher options](Launcher-options)).

## What is on each page

- **Demo** has twelve small scenes, each built around one mechanism, such as a doorway that everybody wants through. Terrain, the open world, comes last.
- **Dotio** has its four difficulties, EASY to LEGENDARY, each with one line about what it means. A pick starts a round. Without one, it is the difficulty you played last.
- **i4sim** begins with NEW FLOOR, where you [draw a factory](I4sim-editor), OPEN A FILE for [a floor somebody sent you](I4sim-floors#giving-a-floor-to-somebody-else), and [the floors you made](I4sim-floors). Then come its showcases, short scenes that each show one behavior, and its factory floors.
- **Evo** has four places to start in one large world: ONE LINE, MAZE, RIFT and RIVER. They start at once, because the creature that founds each family has been to school before the program was built. Behind `>` is OPEN WORLD, a [world of four tribes](Evo-schools-and-duels-world) that already has a past.
- **Reversi** has a card for each opponent, with one line about how it chooses its moves. There are six, from RANDOM to SOLVER, each stronger than the one before. Once you have finished a game against one, its card also shows [your results](Reversi-ladder).
- **Skatepark** has one card, THE PARK, which starts the ride. From there you can also [watch other riders](Skatepark-watch).

![The four difficulties of Dotio](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-difficulty.png)

The labs supply these names and lines themselves. The launcher only sets them out, so that a scene is called the same everywhere. How to play each is on its own page: [Demo](Demo), [Dotio](Dotio-playing), [i4sim](I4sim), [Evo](Evo), [Reversi](Reversi), [Skatepark](Skatepark-riding).

## Cards that play

A card shows a still picture until you point at it. Then, for most cards, the lab itself starts playing inside the card: agents squeeze through the doorway, enemies wander through the maze.

That is the real lab, running without your input, and it must leave no trace. It gets a memory of its own that forgets everything. So a preview is silent, writes no file, and does not become "the difficulty you played last". It is gone before the lab you pick is started.

Some cards keep their still picture: Evo's five cards, Reversi's opponents, Skatepark's park, a scene you wrote yourself, i4sim's NEW FLOOR and OPEN A FILE, and its own screen for choosing a floor. The same goes for any lab whose preview cannot start, so a fault there costs you a moving picture and nothing more.

## When nobody is there

Leave the menu alone for a minute and the labs start to play by themselves, 20 seconds each, over the whole window. So whoever passes a screen at a meeting, or opens the web page and waits, sees what is in here.

Demo shows its CIRCLE, Dotio a round on MEDIUM, i4sim a crossing, and Evo its [world of four tribes](Evo-schools-and-duels-world), the one behind OPEN WORLD; then it starts over. In Dotio a small program walks, aims and fires, and a death starts the next round at once. Reversi has no scene, because its opponents only answer a person's moves and the board would stand still. Skatepark has none either, although [its riders](Skatepark-riders) could ride there by themselves.

A bar at the bottom names the lab. Any key, click or tap, or a turn of the wheel, brings back the menu and does nothing else; moving the mouse is not enough. Like the cards, the scenes are silent and save nothing, and they follow your calm mode. A [lab on its own](#one-lab-on-its-own) has no such scenes.

The rules of waiting and stopping are [the engine's](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays-loop#when-nobody-touches-the-menu).

## Leaving a lab

Open the settings with Ctrl or the SETTINGS button. The first button leads back: SCENARIOS in Demo, DIFFICULTY in Dotio, BLUEPRINTS in i4sim, HABITATS in Evo, OPPONENTS in Reversi. In Skatepark it is LAUNCHER, back to the labs. EXIT ends the program.

The launcher claims no key while you play. Escape belongs to the lab, and only Evo uses it to leave. [Leaving a lab](Launcher-overlays-navigation) lists every way out.

In the browser a page cannot close itself. There the menu shows no EXIT, and every exit of a lab brings you to the menu.

## One lab on its own

`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`, `kinetra_reversi` and `kinetra_skatepark` each start their lab at once, with options of their own. They run in the same loop with the same pages, only with a single lab on the first one. A button that leads to a page thus works there too.

They keep the same settings and data as the launcher. Only the rows about your data are missing from the settings: DATA FOLDER, or on the web EXPORT, IMPORT and THIS BROWSER, are the launcher's own ([scenes and data](Launcher-files)).

## Tests

`kinetra_menu` checks without a window what is on every page: the order, the texts, a picture for every card, and a newcomer who picks each card with the mouse in windows of several sizes. `kinetra_graphics` starts every lab for real and leaves it again. `kinetra_smoke:launcher*` runs the program itself for 120 pictures.

```sh
ctest --preset dev -R '^kinetra_(menu|launcher):'
cmake --workflow --preset graphics
```

What each suite holds, and what to run after which change, is in [launcher code](Launcher-code#tests).
