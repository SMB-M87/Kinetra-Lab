# How an enemy in Dotio decides

An enemy in Dotio does not know where you are until it sees you. From then on it does one of a few things: shoot, chase, hide or throw itself at you. This page follows one enemy through its life, and then explains the rules behind the two decisions that surprise players most.

## Table of contents

- [One enemy's life](#one-enemys-life)
- [The five states](#the-five-states)
- [Colors and signs](#colors-and-signs)
- [When an enemy turns kamikaze](#when-an-enemy-turns-kamikaze)
- [Finding a place to hide](#finding-a-place-to-hide)

[Dotio](Dotio) · [Documentation index](Home)

## One enemy's life

An enemy appears somewhere beyond the edge of your screen and wanders. It comes around a corner and sees you. It stops wandering, takes up a distance, and starts to shoot, a little ahead of you if you are walking.

You step behind a wall. The enemy has lost sight of you, so it plans a route to where you are and follows it. Find you in time and it shoots again. Take too long and it gives up and wanders off.

Say it does find you, and keeps shooting until its bow is empty. Now it is the enemy that wants to get out of sight. It runs to a place you cannot see, reloads there two arrows at a time, and then comes back, usually bolder than before.

And if you have wounded it so badly that the next hit kills it, it may stop caring about any of this and run straight into you.

## The five states

Each of these moods is a *state*: a set of behavior with its own way of moving and its own reasons to stop. An enemy is always in exactly one. [The hunter](Dotio-hunter#how-it-hunts) has a sixth of its own, which no other enemy ever enters.

```mermaid
stateDiagram-v2
    [*] --> Wander
    Wander --> Attack: sees you
    Attack --> Pursue: loses sight
    Attack --> Recover: bow is empty
    Attack --> Kamikaze: one hit left
    Pursue --> Attack: sees you
    Pursue --> Wander: gives up
    Recover --> Pursue: reloaded
    Recover --> Kamikaze: nowhere to hide,<br/>one hit left
```

*Takeaway:* nothing starts until an enemy sees you, and from kamikaze there is no way back.

- **Wander** drifts through the maze without a plan, and [turns away from walls](Dotio-movement#wandering-without-a-plan).
- **Attack** keeps a distance and shoots. The distance grows with the enemy's *fear*, a number from 2 to 10 that each enemy gets when it appears, and with the arrows it has used. A timid enemy with a nearly empty bow stays far away; one that has just begun comes close.
- **Pursue** follows a route to you. Each time it could have shot but does not see you costs it one try. The [difficulty](Dotio-combat#the-four-difficulties) sets how many tries it gets: 6 on EASY, 22 on LEGENDARY. If its bow is more than half empty it puts two arrows back at each try.
- **Recover** runs for cover and reloads while you cannot see it. Once reloaded it draws a new fear, now between 2 and 6. That is why an enemy that has been away comes back bolder.
- **Kamikaze** runs at you, faster than you can walk, shooting what it has left. If it touches you it explodes.

An enemy looks and decides twenty times per second. In between it only moves. In the code each state is a small type in [state.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/state.h) with two functions: `decide` chooses, `execute` moves. Kinetra's `StateMachine` holds the current one. What a state counts during one visit, such as the tries already used, disappears when the enemy leaves it. What must outlive the visit goes into the state's `Memory`.

## Colors and signs

In normal play you cannot see what an enemy is up to. Every enemy is orange-red with a cross, except a kamikaze, which is violet with an exclamation mark. [An elite and the hunter](Dotio-hunter) carry marks of their own. You have to judge the rest from how it moves. Only when you take one down does the [ring around it](Dotio-playing#hits-rings-and-cleared-waves) show the color of the state it was in.

Debug mode shows each state:

| State | Color | Sign |
| --- | --- | --- |
| Wander | Sky blue | Wave |
| Attack | Orange-red | Cross |
| Pursue | Yellow | Chevron |
| Recover | Bluish green | Plus |
| Kamikaze | Violet | Exclamation mark |

The colors are chosen to stay apart for every kind of color vision, and a test checks that. The sign says the same thing a second time, without color. When you zoom so far out that an enemy is only a few pixels wide, the sign is left out.

## When an enemy turns kamikaze

An attacking enemy becomes a kamikaze when it has one hit left *and* three things are true at the same time:

- **it is close**, up to about four cells from you;
- **it is bold**, with a fear below about 4.5;
- **it has used some of its arrows, but not most**: between one and five.

This rule comes from the original game and is written as *fuzzy logic*. Instead of one hard border, "close", "average" and "far" overlap, and the word that fits the distance best wins. [fuzzy.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/fuzzy.h) holds it.

There is a second way in. An enemy that is reloading, is cornered, finds no place to hide and has one hit left also turns kamikaze. Fear plays no part then.

"One hit left" depends on the difficulty. On LEGENDARY an enemy takes four hits, so three of yours come first. On EASY it takes only one, which means that every enemy there has one hit left from the moment it appears. EASY has weaker enemies, but any of them can suddenly charge you.

## Finding a place to hide

An enemy that has to reload looks for a cell from which you cannot be seen. It searches outward from where it stands, nearest cells first, and only on its own side of you, so it never runs past you to safety. It also does not simply take the first hidden cell. A more fearful enemy skips the nearest ones and runs further (`plan_shelter`).

While it is hidden and alone it stays put. It looks for a new place only when you see it and it has nowhere to go, or when you come within two and a half cells.

A search that finds nothing is expensive: it looks at every cell it can reach and takes about 8 milliseconds, half the time there is for a frame. So the enemy remembers that it failed, and does not try again until something has changed: its own cell, yours, its fear or the walls. If you keep walking around a cornered enemy, the search still runs once for each new cell, and you may notice that as a short hitch.
