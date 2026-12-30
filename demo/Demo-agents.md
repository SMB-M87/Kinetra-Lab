# What the agents in Demo do

The figures that walk around in Demo are called *agents*. They are not clever. An agent strolls about, goes where it is told, or stands still, and that is all. What makes them interesting is that there are many of them and they all want to get past each other. This page explains their three moods, the scripts that keep the scenes moving, and the waves that let new agents in.

## Table of contents

- [Three moods](#three-moods)
- [Strolling](#strolling)
- [Going somewhere](#going-somewhere)
- [Sleeping](#sleeping)
- [Showcases](#showcases)
- [Waves](#waves)
- [Scenes as data](#scenes-as-data)

[Demo](Demo) · [Documentation index](Home)

## Three moods

```mermaid
stateDiagram-v2
    [*] --> Wandering
    Wandering --> Travelling: gets a goal
    Holding --> Travelling: gets a goal
    Travelling --> Wandering: arrived, or gave up
    Travelling --> Holding: trip over, in a showcase or a wave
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

The ten scenes from Maze to Rally have a *script* that sends the agents on, so that they keep moving. There are three kinds, in [showcase_scripts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/showcase_scripts.h):

- **Shuttle.** Each agent has a list of stops and goes along them, over and over. The group can wait for each other and leave together, or each can leave by itself. Doorway, Corridor and Circle work like this.
- **Roam.** Each agent gets random points in an area, drawn from the seed. That is Chaos.
- **Follow.** An invisible *lure* travels along a closed line, with places beside it, the *slots*. The agents [divide the slots](Demo-tests-paths#formation-slots) so that together they have the least far to go, and each drives along with its own. Fleet and Swarm do this. In Fleet the formation turns along with its lure.

In a shuttle the agent that walks in front has the stop furthest away. It arrives first and then stands out of the way of those behind it.

You can interfere. An agent that you send somewhere leaves the script until it has arrived there, and then joins in again at the next turn. The rest of the group does not wait for it.

The agents hold where their trip ends, instead of wandering off. A new goal from the script also ends a [passing agreement](Demo-tick#passing), as a goal from you does.

## Waves

A script moves the agents that a scene starts with. In a rush hour groups come in, cross the field and go away again. Such a group is a *wave*, and a scene describes it with a *rule*: when it comes, how many agents it has, where they enter, and which stops they pass. The built-in scene Rush Hour works this way, and you can write waves in [a scene file](Demo-scenes-waves).

The agents enter side by side in their area. If it is full, the rest wait outside and enter as soon as there is room, so none is lost. No more agents enter while the scene holds 200. When there is room again, the group that has waited longest goes first; otherwise a busy entrance could keep the others out forever.

A stop counts as reached when an agent stands still within 2 units of it. An agent that ends up elsewhere, because you sent it away or because its trip took too long, tries the same stop again after a second. At its last stop it leaves the scene, unless the rule says that it stays. Those who stay fill the place around their stop, so standing right beside one of them counts as reached too. Without that, the outer ones would push forever.

A rule can also open a [door](Demo-scenes-doors): a wall that is away for a while. Everybody then plans a new route, you included. In a scene with doors a stop, or a settled neighbor, counts only if no wall stands between. When a door shuts, settled agents that it cuts off from their stop set off again.

A scene can have a script and waves together. The script directs only its own agents. They come first in the list and never leave, so their numbers stay the same.

In the code a rule is a `RulePlan` in `SceneLayout::rules`, and `RuleRunner` ([rule_runner.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/rule_runner.h)) carries the rules out. It refuses a rule that cannot run, such as one with an entrance outside the field. Placing or arranging the agents again ends the rules, and a door then stays as it is. Terrain has no rules, because streaming already changes who is there.

## Scenes as data

A scene is not a piece of code but a value, `SceneLayout`: the walls, where you begin, where the agents start and how large they are, which script they follow, and which [rules](#waves) let waves in and open doors. Terrain is the only exception, because it makes itself.

The scenes that come with Demo and a scene that you write in a [text file](Demo-scenes) are the same kind of thing, and the simulation does not know the difference. `builtin_layout(scenario)` gives the built-in ones; `read_scene` and `scene_json` read and write a file. A test writes every built-in scene to a file, reads it back, and requires that it then runs exactly the same.

In a layout every position is written out. The labyrinth of Maze, for example, is worked out in `builtin_layout`: first a maze with exactly one way between any two cells, and then some extra openings, so that a blocked corridor has a way around. It is always the same maze, whatever the seed. The seed decides only what the script draws while running, such as the points of Chaos.

To add a kind of script, write a class with `agent_count` and `update`, let it send agents only through `ShowcaseLegs::send`, and add it to the variant `Showcase::Script`. `showcase_tests.cpp` tests each kind on its own.
