# Elites and the hunter in Dotio

Most enemies of a difficulty are as strong as each other. Two are not. An elite is a tougher one that turns up now and then, and the hunter comes for you alone, announced, every few minutes. This page tells how you recognize them, what they do differently and what beating them brings.

## Table of contents

- [Elites](#elites)
- [The hunter is announced](#the-hunter-is-announced)
- [How it hunts](#how-it-hunts)
- [When they come](#when-they-come)
- [Invariants and contracts](#invariants-and-contracts)

[Dotio](Dotio) · [Documentation index](Home)

## Elites

An elite is larger than the others and wears a gold ring, with a dot for each hit it can still take. A hit it has taken is a small gray dot, so you can count what is left without looking at the color. It takes three times the hits of an ordinary enemy: three on EASY, twelve on LEGENDARY.

In everything else it is [an enemy like the others](Dotio-enemies). It wanders, shoots, loses you and hides to reload. It can turn kamikaze only when one dot is left.

Shoot one dead and it always leaves a [large gift](Dotio-gifts#what-a-gift-gives), 60 mana or 50 health, for 15 seconds. Walking into it also removes it, for the usual 20 mana, but then there is no gift.

## The hunter is announced

Somebody who keeps moving and saves mana could wait a round out. The hunter is there to prevent that.

Twelve seconds before it comes you hear a warning and read `A HUNTER IS COMING`, with the seconds counting down. An arrow at the edge of the screen points to where it will enter. That is your time to fill your mana and to choose where you want to meet it.

It is dark red, with an arrow head that shows where it is heading and a ring that shows how much it can still take. That is six times the hits of an ordinary enemy.

## How it hunts

The hunter knows none of the moods of the others. It does not wander, gives up nothing and never hides. While it does not see you it searches a route, thinking ahead the way [a hunting group](Dotio-pursuit) does, at level 2 even when STRENGTH is 0. When it sees you it comes straight at you.

```mermaid
flowchart LR
    Rest["Minutes<br/>of rest"] --> Call["Announced:<br/>12 seconds"]
    Call --> Hunt["It hunts you"]
    Hunt -->|"it falls"| Gift["A large gift"]
    Gift --> Rest
    Hunt -->|"you fall"| End["Round over"]
```

*Takeaway:* there is never more than one hunter, and the rest begins only when the last one has fallen.

**It is slow.** It moves at about half your speed. Keep running and it does not catch you; stop, and it does.

**Its touch hurts and does not end it.** Each touch costs 20 health, at most once a second. A kamikaze is gone after its blow, but the hunter stays. It also shoots, a quarter as often as the others.

**Nothing holds it up.** It walks past other enemies, crates do not stop it, and your ally's body does not either. If you leave it so far behind that it would drop out of the game, it comes in again just outside your view, with the hits it already took.

Beating it leaves a large gift, and it counts as one kill.

## When they come

| | EASY | MEDIUM | HARD | LEGENDARY |
| --- | --- | --- | --- | --- |
| Share of new enemies that are elite, at the start | 1% | 2% | 3% | 4% |
| The same after five minutes | 4% | 8% | 10% | 12% |
| First hunter, in minutes | 6 | 6 | 3 | 2 |
| Next hunter, in minutes after the last one fell | 5 | 5 | 3 | 3 |

The share of elites grows evenly over those five minutes and then stays. The numbers stand with the rest of the difficulty in [difficulty.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/difficulty.h).

The hunter's pace is a compromise. The aim was that the [agent](Dotio-agent) reaches ten minutes in three of four MEDIUM rounds. It does so in [about two of three](Dotio-agent#how-far-it-gets), and a faster hunter would cost more. The agent does not know what a hunter is, so this says little about a person. To try another pace, change HUNT FORCE in the debug menu.

## Invariants and contracts

- **The hunter is an enemy in a state of its own**, `Hunt`, in the same slots as the others. Whatever handles enemies, such as shots, the map and a snapshot, handles it too.
- **`Hunts`** ([hunts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/hunts.h)) decides when one is called and where it enters, and remembers its slot. Nothing else may put an enemy into `Hunt` or give its slot away.
- **Its search is a second `PursuitPlanner`.** The group's planner leaves the hunter out, so its plans stay the same with and without one.
- **Elites and the hunter each draw from [a row of chance of their own](Dotio-ticks#chance-that-repeats-itself).** An enemy's place is found first and only then is it made elite. So the maze and the places where enemies appear do not depend on it.
