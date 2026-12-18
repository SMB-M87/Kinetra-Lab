# Your own scenes

How to change a Demo scene or a Dotio balance in a text editor and run it, without a build (#502). A scene file is a JSON file: Demo's holds walls, the player's start and the agents with their script; Dotio's holds the numbers of a difficulty. The built-in scenes stay as they are; a file is your variant of one.

## Table of contents

- [In short](#in-short)
- [Where your scenes live](#where-your-scenes-live)
- [Start from an example](#start-from-an-example)
- [Run a file](#run-a-file)
- [Demo's scene file](#demos-scene-file)
- [Dotio's balance file](#dotios-balance-file)
- [What the problems mean](#what-the-problems-mean)

[Documentation index](README.md) · [Launcher](../launcher/README.md) · [Labs](../labs/README.md)

## In short

```mermaid
flowchart LR
    Example["An example: this page's,<br/>or labs/demo/tests/data/two-groups.json"] -->|"copy"| File["corridor.json,<br/>wherever you like"]
    File -->|"a text editor"| Changed["Your changes"]
    Changed -->|"kinetra --scene FILE"| Run["It plays at once,<br/>or the problems are printed"]
```

*Takeaway:* start from an example, change it, and run it with `--scene`. Since the launcher became a shelf of cards (#937), it has no MY SCENES or SAVE AS FILE card; they return with the `+` card ([#919](https://github.com/SMB-M87/Kinetra-Lab/issues/919)).

## Where your scenes live

A file you run with `--scene` can be anywhere. The launcher's data folder, which keeps your settings, also has a place for scenes, which the launcher will list again with the `+` card:

| Computer | Folder |
| --- | --- |
| Windows | `%APPDATA%\Kinetra-Lab` |
| Linux and others | `$XDG_DATA_HOME/kinetra-lab`, or `~/.local/share/kinetra-lab` |

Demo's scenes are the files `demo/scenes/*.json` there, Dotio's `dotio/scenes/*.json`. Another folder: `kinetra --data DIR`. With `--data memory` nothing is kept. A file there needs a name of only lowercase letters, digits, `.`, `_` and `-`, ending in `.json`, to be listed: `my-corridor.json` will be, `My Corridor.json` will not.

## Start from an example

1. Copy an example: Demo's scene under [Demo's scene file](#demos-scene-file) or [two-groups.json](../labs/demo/tests/data/two-groups.json), Dotio's balance under [Dotio's balance file](#dotios-balance-file) or [swarm.json](../labs/dotio/tests/data/swarm.json).
2. Save it as a `.json` file and change it in a text editor.
3. Run it: `kinetra --scene corridor.json` ([Run a file](#run-a-file)).

A file with problems does not start: the program prints what is wrong. A round on your own Dotio balance does not count for the difficulty's record. A `--scene` file is on no card of the launcher, so it has no still of its own.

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
