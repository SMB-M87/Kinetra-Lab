# Waves in a Demo scene file

A scene can start with all its agents in place, but a station or a school door is different: there, groups come in, cross the room and go away again. In a scene file of Demo you can write such groups down. Each one is called a *wave*. This page gives an example you can play, all the fields, and the mistakes you may meet.

## Table of contents

- [A scene with three waves](#a-scene-with-three-waves)
- [The fields of a wave](#the-fields-of-a-wave)
- [When there is no room](#when-there-is-no-room)
- [Waves beside a script](#waves-beside-a-script)
- [Mistakes in a wave](#mistakes-in-a-wave)
- [Where a wave gets stuck](#where-a-wave-gets-stuck)

[Your own scenes](Demo-scenes) · [Doors](Demo-scenes-doors) · [Demo](Demo) · [Documentation index](Home)

## A scene with three waves

Two walls leave a doorway of 3 units in the middle of the field. One group after another walks through it from left to right, and a few people come the other way:

```json
{
  "format": "demo.scene",
  "version": 2,
  "name": "Station",
  "summary": "Groups walk through a doorway, past two people who wait.",
  "data": {
    "walls": [{"box": [0, 7.75], "half": [0.5, 6.25]}, {"box": [0, -7.75], "half": [0.5, 6.25]}],
    "rules": [
      {"at": 2, "every": 8, "enter": {"agents": 6, "area": [[-21, -4], [-17, 4]], "stops": [[0, 0], [20, 0]]}},
      {"at": 5, "every": 10, "times": 3, "enter": {"agents": 3, "area": [[17, 6], [21, 10]], "stops": [[-20, 8]]}},
      {"enter": {"agents": 2, "area": [[4, -10], [8, -6]], "stops": [[6, -8]], "leave": false}}
    ]
  }
}
```

Save it as `station.json` and play it, as [every scene file](Demo-scenes#start-from-an-example):

```sh
kinetra --scene station.json
```

The list `rules` holds one entry for each wave:

1. After 2 seconds six agents enter at the left. They walk to the doorway and on to the right edge, where they leave. Every 8 seconds six more follow, for as long as you watch.
2. After 5 seconds three agents enter at the right and walk to the left. They come three times, 10 seconds apart.
3. At the very start two agents enter at the lower right and stay there, because `leave` is `false`.

In the last five seconds before a group enters, a ring at its entrance runs out, with the number of agents that are coming in it. Every wave has a color of its own, so you can see who belongs together. There are eight colors, given out in the order of the waves in the file; the ninth wave gets the first one again. After their last stop the agents are gone.

If two rings would lie over each other, only the one that is due first shows. The built-in scene [RUSH HOUR](Demo-playing#rush-hour) works with the same kind of rules. A larger example is [waves.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/data/waves.json), one of the test files.

## The fields of a wave

`rules` goes inside `data`, beside `walls` and the [other fields](Demo-scenes#all-fields). Give the file `"version": 2`. It holds at most 32 rules: waves, and the rules that open a [door](Demo-scenes-doors). The first three fields of a wave say when it comes:

| Field | Meaning | Limits |
| --- | --- | --- |
| `at` | The second at which the first group enters | 0 to 3600; 0 if you leave it out |
| `every` | The seconds from one group to the next | 1 to 3600; without it the rule runs once, so one group enters |
| `times` | How many groups come | 1 to 10,000, and only beside `every`; without it they keep coming |

The seconds are those of the scene, so they stand still while you pause. The fourth field, `enter`, says who comes and where they go:

| Field in `enter` | Meaning | Limits |
| --- | --- | --- |
| `agents` | How many agents a group has | 1 to 50; required |
| `area` | The entrance: its lower left corner, then its upper right one | Inside the field; required |
| `stops` | The points they walk to, in this order | 1 to 256 points inside the field; required |
| `leave` | Whether they go away at the last stop | `true` if you leave it out |

The agents have the `radius` of the scene. They need not stand exactly on a stop: [within 2 units](Demo-agents#waves) is enough.

## When there is no room

The entrance may be smaller than the group. Those who do not fit wait outside and enter once the first have walked on. The same happens when the scene is full, at 200 agents, those of `agents` included. So a wave that is too large is no mistake; it only comes in more slowly.

## Waves beside a script

A file can have `agents` with a [script](Demo-scenes#the-three-scripts) and `rules` too. The script moves only the agents in `agents`, and each wave moves only its own. They do see each other and step aside. That way you can send a crowd straight through a formation.

## Mistakes in a wave

As everywhere in the file, you get [every problem at once, with its place](Demo-scenes#what-the-problems-mean). Counting starts at 0, so `rules/1` is the second wave.

| Problem | What to do |
| --- | --- |
| `/data/rules/1/times: needs every: without it the rule runs once` | Add `every`, or remove `times` |
| `/data/rules/2: needs an action: enter (...) or open (...)` | The rule says when, but not what; add `enter`, or `open` for a [door](Demo-scenes-doors) |
| `/data/rules/0/enter/agents: is missing` | Add it; `area` and `stops` have to be there as well |
| `/data/rules/0/enter/area: needs its lower left corner first, then its upper right one` | Swap the corners, or give the area some width and height |
| `/data/rules/0/enter/area: has no room for an agent of radius 0.55: walls fill it` | Move the entrance or a wall. One free place is enough; the ramps of `props` count as walls |

## Where a wave gets stuck

Three things are not reported, because the file is correct and only the result is not what you want:

- **A stop inside a wall.** The agents walk to a free point beside the wall, and that is often too far from the stop to count. They keep trying and do not leave. Keep every stop clear of the walls.
- **A last stop close to a group that stays.** If it lies just beside the stop where another group stays, the agents that should leave cannot get near enough and pile up. Put the two well apart, or give both waves exactly the same stop.
- **A dead end.** In a corridor 2 units wide without another way out, a group that should leave piles up in the same way. At 4 units wide it goes well.
