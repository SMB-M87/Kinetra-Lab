# Making your own scenes for Demo

You can make a scene for Demo yourself, in a text editor, without building anything. A scene is a small file that says where the walls are, where you start, and where the agents walk. Change a number, start it again, and you see what it does. A scene can also follow a timetable: groups of agents [come in, walk and leave](Demo-scenes-waves), and walls [open and shut](Demo-scenes-doors). This page gives an example, all the fields, and what to do if the file does not work.

## Table of contents

- [Start from an example](#start-from-an-example)
- [Demo's scene file](#demos-scene-file)
- [All fields](#all-fields)
- [The three scripts](#the-three-scripts)
- [What the problems mean](#what-the-problems-mean)
- [Where your scenes live](#where-your-scenes-live)

[Demo](Demo) · [Launcher](Launcher) · [Labs](Labs) · [Documentation index](Home)

Subpages: [Waves in a Demo scene file](Demo-scenes-waves) · [Doors in a Demo scene file](Demo-scenes-doors)

## Start from an example

```mermaid
flowchart LR
    Example["Copy an example"] --> Changed["Change it in<br/>a text editor"]
    Changed --> Run["Run it"]
    Run -->|"it plays, or you<br/>get a list of problems"| Changed
```

*Takeaway:* copy, change, run, and again.

1. Copy the example below, or take [two-groups.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/data/two-groups.json), which is the same.
2. Save it, for example as `corridor.json`, and change something.
3. Run it, from wherever the file is:

```sh
kinetra --scene corridor.json
```

`kinetra_demo --scene corridor.json` does the same. If there is something wrong with the file, no window opens. The program prints what is wrong and stops with exit code 2.

The scenes that come with Demo stay as they are; your file is a scene of its own.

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

Read it like this. There are eight agents, four at the left (`x` is -8) and four at the right. Two walls, each half a unit thick to either side of the middle line, leave an opening of 3 units between them, from `y` = -1.5 to 1.5. The script tells every agent its two stops: where it begins, and the same place on the other side. They pause for a second and turn around together.

Positions are `[x, y]` in units of the world, with the middle of the field at `[0, 0]`. The field runs from `[-22, -14]` to `[22, 14]`, with a wall around it that you do not have to make. An agent of the usual size is a little over one unit wide.

`format` and `version` have to be there. The newest version is 2, the one with [waves](Demo-scenes-waves) and [doors](Demo-scenes-doors); a file of version 1, like this one, works as well. `name` and `summary` are shown to whoever plays it.

## All fields

These go inside `data`. Leave out what you do not need.

| Field | Meaning | Limits |
| --- | --- | --- |
| `agents` | Where each agent begins; not needed in a scene that only has waves | At most 200, inside the field |
| `player` | Where you begin | Inside the field; `[-20, -12]` if you leave it out |
| `radius` | How large every agent is, from its middle to its edge | 0.2 to 2; 0.55 if you leave it out |
| `props` | `true` for the ramps and falling shapes of the scene Gravity | `false` if you leave it out |
| `walls` | A list of boxes and circles | At most 200, with their middle inside the field |
| `script` | What the agents do; without it they wait for you to send them | One of the three below |
| `rules` | The timetable: [waves](Demo-scenes-waves) of agents that enter, and [doors](Demo-scenes-doors) that open | At most 32 |

A wall is a box, `{"box": [x, y], "half": [w, h]}`, or a circle, `{"circle": [x, y], "radius": r}`. Notice `half`: it is the distance from the middle to the edge, so a box with `[0.5, 6.25]` is 1 wide and 12.5 high. `half` goes from 0.01 to 44 by 28, `radius` from 0.01 to 28. A `name` beside it makes the wall a [door](Demo-scenes-doors) that a rule can open.

## The three scripts

**`shuttle`**: every agent goes along its own list of stops, again and again.

- `stops`: for every agent a list of at least two points, in the order of `agents`.
- `turn`: `"together"` to wait until all have arrived, `"alone"` to leave as soon as you are there.
- `pause`: seconds at each stop, 0 to 60.

**`roam`**: every agent goes to random points.

- `area`: `[[x0, y0], [x1, y1]]`, first the corner at the lower left, then the one at the upper right.
- `pause`: as above.

**`follow`**: the agents travel along with an invisible *lure*.

- `lures`: a list of `{"loop": [[x, y], ...], "speed": v, "start": d}`. The loop is a closed line; `speed` is above 0 and at most 30 units per second; `start` is how far along the loop the lure begins, 0 to 10,000.
- `slots`: for every agent `{"lure": i, "offset": [x, y]}`, which lure it follows and its place beside it. The first lure is number 0.
- `rotate`: `true` if the places turn along with the direction of the lure.

You can use one script per scene. The same kinds move the [built-in scenes](Demo-agents#showcases).

## What the problems mean

A problem begins with its place in the file, and then says what is wrong. Counting starts at 0, so `agents/3` is the fourth agent.

| Problem | Meaning |
| --- | --- |
| `/data/radius: 0.05 is below 0.2` | The value is out of its range |
| `/data/agents/3: [30,0] is outside the field` | The fourth agent (counting from 0) is placed outside the field |
| `/data/warp: is not a known field` | A name the format does not have, often a typo; a misspelt name is never silently ignored |
| `/data/script/shuttle/stops: ...` | The script and the agents do not match, such as a list of stops per agent |
| `/data/rules/0/enter/stops: is missing` | The first wave has no stops ([more on waves](Demo-scenes-waves#mistakes-in-a-wave)) |
| `line 4, column 12: ...` | The file is no valid JSON there, such as a missing comma |
| `/format: ...` | The file is not a Demo scene, such as Dotio's balance file of an older version |

You get all problems at once, so you can solve them in one go. A misspelled name is never skipped in silence: you would only wonder why nothing changes. A file made for a newer version of the program is refused too, with `/version: 3 is newer than this build reads (2)`. The program never changes your file.

## Where your scenes live

A file you start with `--scene` can be anywhere, and it does not appear in the launcher.

There is a folder for scenes beside your settings, `demo/scenes/`, in `%APPDATA%\Kinetra-Lab` on Windows and in `~/.local/share/kinetra-lab` on Linux. `--data DIR` chooses another folder ([saved data](Shared-saved-data)). The launcher does not list the scenes in it at the moment. When it does, a file will need a name with only lower-case letters, digits, `.`, `_` and `-` that ends in `.json`: `my-corridor.json` is good, `My Corridor.json` is not.

On the web page there are no files that you can reach. If a friend sends you a scene, open the settings panel of any lab, press IMPORT and choose the file. It is then kept in your browser under the `name` in the file, with a number behind it if you already have one with that name. Playing it there has to wait until the launcher lists your scenes. If the browser has no room, or the file is not a scene, the panel says so and nothing is kept.
