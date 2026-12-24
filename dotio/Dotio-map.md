# How Dotio's map works

The maze has no end and no landmarks, so the way back is easy to lose. That is why Dotio draws a map while you walk. It shows only what you have seen yourself, and it forgets everything when you die.

## Table of contents

- [The small map and the large one](#the-small-map-and-the-large-one)
- [What counts as seen](#what-counts-as-seen)
- [How the map remembers](#how-the-map-remembers)
- [Changing what it shows](#changing-what-it-shows)

[Dotio](Dotio) · [Documentation index](Home)

## The small map and the large one

The **small map** sits at the top right. It shows a piece of the maze around the camera, 40 cells wide and 28 high. You are a dot in it, and so is every enemy that is on your screen at that moment. [Your ally](Dotio-gifts#a-cage-and-its-ally) has a green dot. An enemy behind the edge of the screen is not on the map either, so the map never warns you early. Gifts and cages are never on it. A thin outline marks the part of the maze you are looking at. The map itself stays flat in [every view](Shared-views). In 3D you see a floor that is wide at the top and narrow at the bottom, and the outline is the box around it, so near the bottom it is wider than what you see.

The **large map** opens with M or a click on the small one. It shows everything you have seen in this life at once. The game does not pause for it: enemies keep coming while you read. M or any click closes it, and that click does not count as a shot.

You can fold the small map away, fade it or put it somewhere else; [bars, help and sound](Dotio-hud#moving-and-fading) tells how. In a small window it shrinks along, to at most 40% of the width and 35% of the height. And while you inspect an enemy it makes room, because the inspector uses the same corner.

## What counts as seen

A cell counts as seen when it has been inside your normal view: the size of the window, at the widest zoom you can play with. Whether you had zoomed in does not matter, and neither does flying around with the Ghost camera. Seen means that *you* were near enough, not that the camera happened to pass by.

A cell you have not seen stays dark. Walls do not hide anything: a room behind a wall is on the map as soon as it was on your screen.

## How the map remembers

The maze itself never changes. A cell is computed from the seed and its place, so it is the same wall or the same floor whenever you come back. The map can therefore remember a cell once and never look at it again.

`ExploredMap` does the remembering. It divides the maze into squares of 32 by 32 cells and keeps two bits for each cell: have you seen it, and is it a wall? One square takes 256 bytes, and it takes them only once you see its first cell.

```mermaid
flowchart LR
    View["Your normal view"] -->|"each frame"| Explored["ExploredMap:<br/>seen? wall?"]
    Explored --> Content["What to draw:<br/>cells, dots, outline"]
    Enemies["Enemies on screen"] --> Content
    Content --> Kit["Kinetra's map panel"]
```

*Takeaway:* the map only reads the game and changes nothing in it, so a round goes the same with or without it.

The drawing is done by a panel from Kinetra, `kinetra::ui::minimap`, which Evo's open world uses too. Dotio only hands it cells and dots. It joins neighboring cells in a row into one box, so that a long wall is one shape instead of forty. It does not join rows to each other yet. After a very long life the large map therefore draws thousands of boxes per frame while it is open.

## Changing what it shows

Three choices decide the look, and they stand together in one constant, `map_style`, in [presentation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/presentation.h):

- **where the map shows**: only the small one, only the large one, or both;
- **which enemies it shows**: none, those on your screen, or every enemy the game is computing;
- **what an unseen or distant cell looks like**: dark, fading once it is out of view, or in the maze's own colors.

Dotio uses both maps, the enemies on screen, and dark. Every other option is drawn and tested as well, in [map_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/map_tests.cpp), so trying one out is a change of one line. Tests can only tell you that it works; whether it makes the game better you have to play.
