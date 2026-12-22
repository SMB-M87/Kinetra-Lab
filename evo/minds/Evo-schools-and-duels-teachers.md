# How Evo's creatures learn from the other labs

Before a creature lives in a world of its own, it can learn to move by watching. Its teachers are the characters of three other labs, whose behavior was written by hand. This page tells how watching turns into lessons, what each lab teaches, and which extra lessons were tried and left out.

## Table of contents

- [One lesson](#one-lesson)
- [Why it works for food](#why-it-works-for-food)
- [What each lab teaches](#what-each-lab-teaches)
- [Fair shares](#fair-shares)
- [Extra lessons that are switched off](#extra-lessons-that-are-switched-off)
- [What always holds](#what-always-holds)

[Schools and duels](Evo-schools-and-duels) · [Evo](Evo) · [Documentation index](Home)

## One lesson

The school runs a scene of another lab without a window. Ten times per simulated second it looks at every moving character and writes down what a creature *in its place* would sense: how fast it goes, what is near it on each side, and where it is heading. A tenth of a second later it sees how the character's velocity changed. That pair, a situation and what the teacher did in it, is a *lesson*.

```mermaid
sequenceDiagram
    participant T as Teacher in its lab
    participant S as School
    participant B as Brain of the pupil
    S->>T: run the scene without a window
    T-->>S: where it is, what is near
    T-->>S: how it moved a moment later
    S->>B: in this situation, do that
    B->>B: change the weights a little
```

*Takeaway:* the teacher never knows it is being watched; the school only reads the lab's public interface.

Then a random brain sees 60,000 of these lessons in random order. After each one its weights move a small step toward the teacher's answer, by gradient descent. The result is one founder, and its descendants form a *tribe*.

## Why it works for food

None of the teachers ever eats. How can a pupil then find food? Because of one shared sense, the *attractor*: the point a body is drawn to. For a teacher that is the next point of its route. For a grazer it is the nearest food it smells, and for a hunter the nearest grazer. A brain that learned "go to that point, around what is in the way" can use it for all three.

What teachers do not show, a pupil does not learn. None of them calls, and none meets a hunter. Those answers stay random until evolution finds something better.

## What each lab teaches

| Lab | Who is watched | Drawn to | Tribe |
| --- | --- | --- | --- |
| Demo | Steering agents in eleven scenarios | The next point of their route | Orange |
| Dotio | Enemies in a game at each difficulty | The player, or the next point of a route | Sky blue |
| i4sim | Movers in six showcases and on five factory floors | Their next goal | Green |

**Dotio** is the odd one. The player stands still during the game, and enemies wander most of the time without any goal. Only about a tenth of its lessons has something to head for. Dotio and i4sim both have their vertical axis pointing down, so their scenes are mirrored first. Otherwise left would become right.

**i4sim** can also teach waiting: a mover that has a goal but stands still for another gives the lesson "do nothing".

You choose with `--school demo`, `dotio`, `i4sim` or `all`, the default. A run then starts with 16 creatures for each school. `--unschooled` skips school and starts from a random brain.

## Fair shares

A crowded scene gives thousands of lessons, a doorway with a few agents only some hundreds. Drawn from one big heap, the crowd would drown the doorway. So each scenario, difficulty and floor is a *subject* of its own. The school first draws a subject and then a lesson from it, and all subjects weigh the same. The list of subjects of a lab is its *curriculum* ([curricula.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/curricula.h)).

## Extra lessons that are switched off

Three ideas for richer lessons were built and measured. All lost to the plain lessons, so they are off. They remain as options, for whoever wants to try them in another setting.

- **More variation** (`--school-cells N`): each subject is also watched in scenes with other speeds, steering weights or numbers of agents. Pupils did worse on an exam with unseen scenes.
- **A flock as a teacher** (`--school-boids`): Demo's school gets one more subject, three flocks of sixteen birds that steer by Reynolds' rules. Pupils lost against those without it.
- **Hints about attention** (`--school-debug-layers`): Demo's and i4sim's teachers also tell which neighbor they were steering around, so that a [mind](Evo-minds#attention) learns what to look at. It did learn that, and still lost its duels. Reflex brains have no attention, so for them the option changes nothing.

To compare pupils yourself, `--school-exam N` measures how far each one is from its teachers on `N` seeds it never saw. The exam is the same whatever options taught the pupil. The numbers so far are in the [findings](Evo-findings).

## What always holds

- **The school only reads.** It never changes another lab. It is also the one part of Evo that may look into other labs at all ([Lab boundaries](Work-agent-guide#lab-boundaries)).
- **One function describes a situation**, `sense()` in [senses.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/senses.h), for teachers and creatures alike. If they differed, a pupil would learn answers to questions it never gets.
- **A seed gives the same pupil** on every computer. School can run on a thread of its own while the window waits, and the result does not depend on how fast that thread runs.
- **i4sim's school needs its factory floors.** If you move the `kinetra_evo` program to another folder, bring the folder `i4sim-blueprints` along.
