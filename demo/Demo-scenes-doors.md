# Doors in a Demo scene file

A gate that opens every ten seconds, a second exit for the busy hour: a crowd gets interesting when the way through changes while it walks. In a scene file of Demo you can give a wall a name and say when it is away. This page gives an example you can play, the fields, what the agents do before a shut door, and the sizes that make it work.

## Table of contents

- [A gate that opens every ten seconds](#a-gate-that-opens-every-ten-seconds)
- [The fields of a door](#the-fields-of-a-door)
- [A door never shuts on somebody](#a-door-never-shuts-on-somebody)
- [What the agents do](#what-the-agents-do)
- [Sizes that work](#sizes-that-work)
- [Mistakes in a door](#mistakes-in-a-door)

[Your own scenes](Demo-scenes) · [Waves](Demo-scenes-waves) · [Demo](Demo) · [Documentation index](Home)

## A gate that opens every ten seconds

Two walls leave an opening of 3 units, and a third wall, with a name, fills it:

```json
{
  "format": "demo.scene",
  "version": 2,
  "name": "Gate",
  "summary": "Groups wait at a gate that opens every ten seconds.",
  "data": {
    "walls": [
      {"box": [0, 7.75], "half": [0.5, 6.25]},
      {"box": [0, -7.75], "half": [0.5, 6.25]},
      {"box": [0, 0], "half": [0.3, 1.5], "name": "gate"}
    ],
    "rules": [
      {"at": 2, "every": 10, "enter": {"agents": 6, "area": [[-21, -4], [-17, 4]], "stops": [[-5, 0], [20, 0]]}},
      {"at": 8, "every": 10, "open": "gate", "for": 4}
    ]
  }
}
```

Save it as `gate.json` and play it with `kinetra --scene gate.json`. After 2 seconds a [wave](Demo-scenes-waves) of six enters at the left, walks to its first stop and waits there. At second 8 the gate opens for 4 seconds, and the group walks through to the right edge. Ten seconds later all of it happens again.

On the screen a shut door is a wall with a red outline on top. While it is open, the wall is gone and a green outline on the floor shows where it will come back. The built-in scene [RUSH HOUR](Demo-playing#rush-hour) has a door too.

## The fields of a door

A door takes two things: a wall with a `name`, and an entry in `rules` that opens it. The file needs `"version": 2`.

| Field | Where | Meaning | Limits |
| --- | --- | --- | --- |
| `name` | In a wall, a box or a circle | What the rule calls it | 1 to 60 characters, different for every wall |
| `open` | In a rule, in place of `enter` | The name of the wall that goes away | Must be the name of a wall |
| `for` | Beside `open` | How many seconds it is away | Above 0, at most 3600, and not longer than `every`; required |

`at`, `every` and `times` say when, just as [for a wave](Demo-scenes-waves#the-fields-of-a-wave). A door is shut at the start, unless a rule opens it at second 0. Several rules may open the same door; it is open while any of them runs. A wall with a name that no rule opens is an ordinary wall.

You, the agents of `agents` and the shapes of `props` may not begin inside a door.

## A door never shuts on somebody

When its time is over and somebody is still in the doorway, the door waits and shuts as soon as the doorway is clear. Otherwise a wall would appear inside a body. You can hold a door open yourself by standing in it, and a fallen shape does it too. Leaning against a door does not count.

A door that shuts late still opens on time the next round.

## What the agents do

Whenever a door opens or shuts, everybody plans a new route. So a crowd takes a shortcut the moment it appears, and turns to another way when it goes. Nobody has to be told.

If there is no other way, an agent waits where it is and looks again every two seconds. That is why the example has a stop before the gate: without it, the group would stand at its entrance until the gate opens.

In a scene with doors a wall counts when an agent [reaches a stop](Demo-agents#waves): standing close to it on the wrong side of a door is not enough. Agents that had settled at their last stop and are cut off from it by a door set off again.

## Sizes that work

These things are not reported, because the file is correct and only the result is not what you want:

- **A narrow doorway.** Make a door, and any gap, at least 2.8 units wide. Routes are planned on a grid of 1 unit, so between 1.7 and 2.8 there is a way through at some places only, and below that at none.
- **A stop in the doorway.** Keep every stop at least 1.2 units from the middle of a door, also the stops of a [script](Demo-scenes#the-three-scripts). Closer by, an agent of a script turns round at the shut door as if it had arrived.
- **A group that stays near a door.** Give a wave with `"leave": false` a last stop at least 4 units away. A settled group spreads out, and one agent that drifts into the doorway holds the door open.
- **A stop at the mouth of a gap that two groups share.** The group that waits there blocks the other, and both jam.

## Mistakes in a door

As everywhere in the file, you get [every problem at once, with its place](Demo-scenes#what-the-problems-mean), counted from 0.

| Problem | What to do |
| --- | --- |
| `/data/rules/1/open: names no wall: "gaet"` | Write the name as it stands in the wall |
| `/data/rules/1/for: is missing: how many seconds the wall is away` | Add `for` |
| `/data/rules/1/for: 12 is longer than every, 10` | Shorten `for`, or lengthen `every` |
| `/data/walls/2/name: is also the name of wall 0` | Give each door its own name; one rule opens one wall |
| `/data/player: stands in the wall "gate", which opens and closes` | Begin beside the door |
| `/data/rules/1: has two actions, enter and open: give each a rule of its own` | Split it into two rules |
