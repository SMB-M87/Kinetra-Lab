# Kinetra-Lab documentation

Kinetra-Lab is a collection of small worlds you can play with and look inside: a crowd that finds its way, a survival game in an endless maze, a factory floor full of moving machines, creatures that evolve, a board game, and a park to skate in. They are called labs. All six run on the same engine, [Kinetra](https://github.com/SMB-M87/Kinetra), and one launcher starts them.

![The first page of the launcher, with four of the six labs](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher.png)

You need no knowledge of the engine to start here. To play, take the [quick start](Project-overview#quick-start) or the ready-made build for Windows from the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases). To get an impression first, watch one of the [videos](Releases#videos).

## Table of contents

- [The labs](#the-labs)
- [Where to go next](#where-to-go-next)
- [The map](#the-map)
- [Shared code and launcher](#shared-code-and-launcher)
- [Tools](#tools)
- [History](#history)
- [Releases](#releases)
- [Way of working](#way-of-working)

[Project overview](Project-overview) · [Agent rules](Work-agent-guide) · [Kinetra's wiki](https://github.com/SMB-M87/Kinetra/wiki)

## The labs

### Demo

Some fifty agents live among rocks, walls and narrow doors, each with its own place to go. How do they get through a doorway without a jam? Demo shows it, scene by scene, and lets you walk among them.

![Demo: agents finding their way](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/demo-clip.gif)

[Demo](Demo) tells what each scene shows. You can also write [a scene of your own](Demo-scenes).

### Dotio

You are alone in a maze without end, and the enemies in it think: they chase you, run out of arrows, hide to reload, and sometimes throw themselves at you. How long do you last?

![Dotio: a fight in the maze](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/dotio-clip.gif)

[Dotio](Dotio) is the place to start, and [how an enemy decides](Dotio-enemies) is a good first look inside.

### i4sim

A factory seen from above. Machines make products, and movers carry them from one to the next without colliding and without blocking each other, more than a hundred of them on the largest floor.

![i4sim: movers on a factory floor](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/i4sim-clip.gif)

[i4sim](I4sim) explains the factory, and in [its editor](I4sim-editor) you draw a floor of your own.

### Evo

Creatures with small brains learn from watching the other labs, and then evolution takes over. They gather, make fire, build huts and teach each other, and what they know can be lost again.

![Evo: camps in the meadow](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-camps-clip.gif)

[Evo](Evo) tells what you see and what you can do to that world yourself.

### Reversi

The board game in which caught discs change color. You place yours by mouse or tap, against one of six opponents, from one that plays by chance to one that calculates the end of the game, and the board shows every move you can make.

[Reversi](Reversi) tells how to play, [its rules](Reversi-rules) how a board fits in two numbers, [its opponents](Reversi-opponents) how a computer chooses a move, [its ladder](Reversi-ladder) how your results are kept, and [looking back](Reversi-look-back) which move cost you a game.

### Skatepark

A park of ramps, rails and stairs in which you ride a skateboard, seen from behind the board: pump the bowl, flip the board under your feet and slide along a rail. Then change the park, ride it at once and keep it, or watch others ride it. [Riding the skatepark](Skatepark-riding) has the keys, [tricks and grinding](Skatepark-tricks) tells what you can do in the air, [Skatepark](Skatepark) how the park is described, [BUILD](Skatepark-build) how to change it, [building](Skatepark-building) why a part may not stand somewhere, [your parks](Skatepark-parks) how to keep them, [watching](Skatepark-watch) how to see others ride, [other riders](Skatepark-riders) how those find their way, and [the park file](Skatepark-park-file) how a park becomes a text.

## Where to go next

- **You want to play.** Read about [the launcher](Launcher), then the page of one lab. In every lab the `?` button explains what you point at.
- **You are curious how it works.** Pick one lab and follow the links on its page. Then [what the labs share](Labs), and Kinetra's [architecture](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture) for the engine below.
- **You want to change something.** Start with [system architecture](Shared-architecture) and [way of working](Work).

## The map

```mermaid
flowchart TD
    Overview["Project overview"] --> Labs["What the labs share"]
    Labs --> Each["A page per lab: Demo, Dotio,<br/>i4sim, Evo, Reversi and Skatepark"]
    Overview --> Launcher["Launcher"]
    Labs --> Tools["Tools that look inside"]
    Tools --> History["History: measurements"]
    Overview --> Work["Way of working"]
    Work --> Releases["Releases and videos"]
    Labs --> Core["Kinetra's own wiki"]
```

*Takeaway:* every lab's page stands on its own. Each theme has one page that tells the whole story in short and leads to the rest.

## Shared code and launcher

- [What the labs have in common](Labs), from the keys to the explain cards.
- [The launcher](Launcher) and [the panels you find in every lab](Launcher-overlays): the menu, the settings, time and the debug menu.
- [How Kinetra-Lab is put together](Shared-architecture): the layers of a lab, what starts it, and how to read the lines it draws in debug mode.
- [What the labs save, and where](Shared-saved-data).
- [Finding out what went wrong in a lab](Shared-diagnostics): logs, recordings, and a program that drives a lab.
- [How fast the labs run](Shared-performance), [Kinetra-Lab on Windows](Shared-windows) and [how Kinetra-Lab uses the engine](Shared-external).

## Tools

[Tools](Tools) lists them all. You will meet these first: the [experiment harness](Tools-bench), which plays a lab hundreds of times to find out whether a change is really better; the [capture tool](Tools-capture), which makes the pictures and videos; and the [choice of checks](Tools-verify), which tells what to test after a change.

## History

[History](History) keeps how the numbers of each lab moved over time, and Evo's log of decisions. It is a record to look something up in, not to read through. Older designs are under [design documents](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents).

## Releases

[Releases and videos](Releases) lists every version with what it added, every video, and how a version is made.

## Way of working

The labs are made by a user and AI agents together. [Way of working](Work) tells how a change gets in, and how you can contribute. What is being worked on now are the [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) labelled `now`; what is planned stands on the [roadmap board](https://github.com/users/SMB-M87/projects/8).

These pages are written on the `wiki` branch of the repository and published from there; please do not edit the wiki directly ([where a page lives](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation#where-a-page-lives-and-how-it-changes)).
