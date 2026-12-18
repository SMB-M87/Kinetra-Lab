# Your own scenes

How to change a Demo scene or a Dotio balance in a text editor and run it, without a build (#502). A scene file is a JSON file: Demo's holds walls, the player's start and the agents with their script; Dotio's holds the numbers of a difficulty. The built-in scenes stay as they are; a file is your variant of one.

## Table of contents

- [In short](#in-short)
- [Where your scenes live](#where-your-scenes-live)
- [Start from a built-in](#start-from-a-built-in)
- [Run a file](#run-a-file)
- [Demo's scene file](#demos-scene-file)
- [Dotio's balance file](#dotios-balance-file)
- [What the problems mean](#what-the-problems-mean)

[Documentation index](README.md) · [Launcher](../launcher/README.md) · [Labs](../labs/README.md)

## In short

```mermaid
flowchart LR
    Built["A built-in: CORRIDOR, HARD, ..."] -->|"SAVE AS FILE"| File["demo/scenes/corridor.json<br/>in the data folder"]
    File -->|"a text editor"| Changed["Your changes"]
    Changed -->|"the launcher starts again"| Mine["MY SCENES: it plays,<br/>or shows its problems"]
    Changed -->|"kinetra --scene FILE"| Run["It plays at once,<br/>or the problems are printed"]
```

*Takeaway:* SAVE AS FILE gives you a file to change; MY SCENES and `--scene` run it.

## Where your scenes live

In the launcher's data folder, which also keeps your settings:

| Computer | Folder |
| --- | --- |
| Windows | `%APPDATA%\Kinetra-Lab` |
| Linux and others | `$XDG_DATA_HOME/kinetra-lab`, or `~/.local/share/kinetra-lab` |

Demo's scenes are the files `demo/scenes/*.json` there, Dotio's `dotio/scenes/*.json`. Another folder: `kinetra --data DIR`. With `--data memory` nothing is kept, and a saved scene is gone when the program ends. A file you put there yourself is listed too when its name has only lowercase letters, digits, `.`, `_` and `-`, and ends in `.json`: `my-corridor.json` is listed, `My Corridor.json` is not.

## Start from a built-in

1. In the launcher, open DEMO, then BUILD, then SAVE AS FILE; or DOTIO, then SAVE AS FILE.
2. Pick a built-in, such as CORRIDOR or HARD. It is written as a file named after it, such as `demo/scenes/corridor.json`; when that name is taken, a number is added (`corridor-2.json`), so a file of yours is never written over. A panel shows where the file went.
3. Open that file in a text editor, change it and save it.
4. Start the launcher again: the scene is under MY SCENES (DEMO, BUILD, MY SCENES; or DOTIO, MY SCENES). The menu lists the files as they were when it started.

A file with problems is listed too, but does not start: its card lists what is wrong. A round on your own Dotio balance does not count for the difficulty's record. When the data folder cannot be read or written, MY SCENES or the panel after SAVE AS FILE says why, and the launcher goes on.

On the web page, the browser keeps its data in its own storage, which no text editor opens. To bring a scene file there, such as one a friend sent you, open the settings panel of any lab, press IMPORT, and choose the file: a Demo scene (`"format": "demo.scene"`) goes to `demo/scenes/`, a Dotio balance (`"format": "dotio.balance"`) to `dotio/scenes/`, named after the scene's `name`, with a number added when that name is taken. A file of any other format is refused, and a browser without room keeps nothing; either way the panel says so. For now the launcher does not list your own scenes: an imported scene is kept in the browser and appears under MY SCENES once the launcher lists your scenes again ([#919](https://github.com/SMB-M87/Kinetra-Lab/issues/919)).

## Run a file

Any scene file runs from the command line, from wherever it is:

```sh
kinetra --scene corridor.json
kinetra_demo --scene corridor.json
kinetra_dotio --scene swarm.json
```

`kinetra` starts the lab the file names. A broken file prints every problem and exits with code 2, before a window opens.

## Demo's scene file

Two groups of four that swap sides through one doorway:

```json
{
  "format": "demo.scene",
  "version": 1,
  "name": "Two groups",
  "summary": "Two groups of four swap sides through one doorway and come back.",
  "data": {
    "agents": [[-8, -3], [-8, -1], [-8, 1], [-8, 3], [8, -3], [8, -1], [8, 1], [8, 3]],
    "player": [-20, -12],
    "radius": 0.55,
    "script": {
      "shuttle": {
        "pause": 1,
        "stops": [
          [[-8, -3], [8, -3]], [[-8, -1], [8, -1]], [[-8, 1], [8, 1]], [[-8, 3], [8, 3]],
          [[8, -3], [-8, -3]], [[8, -1], [-8, -1]], [[8, 1], [-8, 1]], [[8, 3], [-8, 3]]
        ],
        "turn": "together"
      }
    },
    "walls": [{"box": [0, 7.75], "half": [0.5, 6.25]}, {"box": [0, -7.75], "half": [0.5, 6.25]}]
  }
}
```

Every field, the three scripts (`shuttle`, `roam`, `follow`) and their limits (at most 200 agents and 200 walls, everything inside the field, a radius of 0.2 to 2) are in [Demo's scene files](../labs/demo/README.md#scene-files).

## Dotio's balance file

Hard's world with 30 enemies at once that fall to one hit; every setting left out takes the value of its `base` difficulty:

```json
{
  "format": "dotio.balance",
  "version": 1,
  "name": "Swarm",
  "summary": "Hard's world with 30 enemies at once that fall to one hit",
  "data": {
    "base": "hard",
    "settings": {"activeSpawnLimit": 30, "enemyHits": 1, "movementMultiplier": 1.3},
    "tuning": {"wander": "steering"}
  }
}
```

Every setting, the enemies' forces and their ranges are in [Dotio's balance file](../labs/dotio/README.md#the-balance-file).

## What the problems mean

A problem names its place in the file as a path, then what is wrong:

| Problem | Meaning |
| --- | --- |
| `/data/radius: 0.05 is below 0.2` | The value is out of its range |
| `/data/agents/3: [30,0] is outside the field` | The fourth agent (counting from 0) is placed outside the field |
| `/data/warp: is not a known field` | A name the format does not have, often a typo; a misspelt name is never silently ignored |
| `/data/script/shuttle/stops: ...` | The script and the agents do not match, such as a list of stops per agent |
| `line 4, column 12: ...` | The file is no valid JSON there, such as a missing comma |
| `/format: ...` | The file is not a Demo scene or a Dotio balance |

Every problem is listed at once, so the whole file can be fixed in one go. A file from a newer version of the program is reported and left as it is: the program never changes or moves your file.
