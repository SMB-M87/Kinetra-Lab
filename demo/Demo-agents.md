# What the agents in Demo do

The figures that walk around in Demo are called *agents*. They are not clever. An agent strolls about, goes where it is told, or stands still, and that is all. What makes them interesting is that there are many of them and they all want to get past each other. This page explains their three moods, and the scripts that keep the scenes moving.

## Table of contents

- [Three moods](#three-moods)
- [Strolling](#strolling)
- [Going somewhere](#going-somewhere)
- [Sleeping](#sleeping)
- [Showcases](#showcases)
- [Scenes as data](#scenes-as-data)

[Demo](Demo) · [Documentation index](Home)

## Three moods

```mermaid
stateDiagram-v2
    [*] --> Wandering
    Wandering --> Travelling: gets a goal
    Holding --> Travelling: gets a goal
    Travelling --> Wandering: arrived, or gave up
    Travelling --> Holding: arrived, in a showcase
    Wandering --> Holding: a showcase starts
```

*Takeaway:* a trip always ends, by arriving or after 20 seconds, and only a new goal gets a standing agent moving again.

An agent has arrived when it is within 0.6 units of its goal. That is about its own size. In a crowd nobody can stand on the exact spot, so asking for more would only cause pushing.

The limit of 20 seconds is there for the same reason. If the goal cannot be reached, the agent gives up and does not keep shoving forever.

In the code each mood is a small type with the data of one visit, held by Kinetra's `StateMachine` as `Agent::Activity`. To add a mood, write such a type, enter it with `activity_.change<State>(*this)`, and say what `wandering()` and `holding()` answer for it.

## Strolling

An agent without a goal wanders. By default it does so without a plan. It looks at a point 3 units ahead that moves to and fro at random, and walks toward it. That gives a calm, winding path. The [idea](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation) is known as Reynolds' wander.

Two rules keep it from going wrong:

- **It stays near home.** Home is where it was placed, and its range is 12 units. Beyond 60 % of that it is drawn back, more strongly the further it goes.
- **It gets out of a corner.** If it does not get ahead, it turns on the spot, half a turn in about one and a half seconds, until there is room. As long as it is stuck, the pull toward home lets go, or it would keep turning into the same wall.

WANDER in the debug menu switches to another way: short planned routes to points 4 to 8 units away. That looks more purposeful and costs more computing.

## Going somewhere

An agent with a goal always plans a route, because the goal may be behind a wall. It uses Kinetra's [planner](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation), with points one unit apart that stay 0.85 units away from everything. That margin is cautious: it treats the agent as a circle and may refuse a gap that it would just fit through.

It plans again every two seconds and when the terrain changes. If there is no route at that moment, it drops the old one but keeps the goal, and tries again later.

On the way it avoids the others by steering. If they push it so far aside that a wall comes between it and its next point, it plans again at once, at most every quarter of a second.

Your own walk after a click works the same way, except that you have arrived within 0.4 units, and that any key ends it.

A click selects the first agent within one unit that is awake. The selection remembers its *home*, not its number, because numbers change when others disappear.

## Sleeping

Agents outside the [active area](Demo-streaming#two-areas-around-you) sleep. That is no fourth mood but a pause of whatever it was doing: mood, goal and timers stay, only the route is dropped. A sleeper stands like a rock, and others walk around it. If a scene gives it a goal, it leaves as soon as it wakes.

An agent at the very edge of the active area can therefore walk out of it and fall asleep on the spot.

## Showcases

From Maze on, every scene has a *script* that sends the agents on, so that it keeps moving. There are three kinds, in [showcase_scripts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/showcase_scripts.h):

- **Shuttle.** Each agent has a list of stops and goes along them, over and over. The group can wait for each other and leave together, or each can leave by itself. Doorway, Corridor and Circle work like this.
- **Roam.** Each agent gets random points in an area, drawn from the seed. That is Chaos.
- **Follow.** An invisible *lure* travels along a closed line, and each agent has a fixed place beside it, its *slot*. Every quarter of a second an agent is sent to where its slot will be half a second later. Fleet and Swarm do this. In Fleet the formation turns along with its lure.

In a shuttle the agent that walks in front has the stop furthest away. It arrives first and then stands out of the way of those behind it.

You can interfere. An agent that you send somewhere leaves the script until it has arrived there, and then joins in again at the next turn. The rest of the group does not wait for it.

The agents hold where their trip ends, instead of wandering off. A new goal from the script also ends a [passing agreement](Demo-tick#passing), as a goal from you does.

## Scenes as data

A scene is not a piece of code but a value, `SceneLayout`: where the walls are, where you begin, where the agents start and how large they are, and which script they follow with which stops. Terrain is the only exception, because it makes itself.

That has a practical benefit. The scenes that come with Demo and a scene that you write in a [text file](Demo-scenes) are the same kind of thing, and the simulation does not know the difference. `builtin_layout(scenario)` gives the built-in ones; `read_scene` and `scene_json` read and write a file. A test writes every built-in scene to a file, reads it back, and requires that it then runs exactly the same.

In a layout every position is written out. The labyrinth of Maze, for example, is worked out in `builtin_layout`: first a maze with exactly one way between any two cells, and then some extra openings, so that a blocked corridor has a way around. It is always the same maze, whatever the seed. The seed decides only what the script draws while running, such as the points of Chaos.

To add a kind of script, write a class with `agent_count` and `update`, let it send agents only through `ShowcaseLegs::send`, and add it to the variant `Showcase::Script`. `showcase_tests.cpp` tests each kind on its own.
