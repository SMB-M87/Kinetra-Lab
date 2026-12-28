# How Skatepark's riders find and plan a ride

Nobody draws a route for the [other riders](Skatepark-riders). They look for things to ride themselves, try a plan out before you see it, and agree with the others who goes where. This page tells how, and what a rider does when it is held up.

## Table of contents

- [Finding lines in any park](#finding-lines-in-any-park)
- [First rehearse, then ride](#first-rehearse-then-ride)
- [Keeping clear of each other](#keeping-clear-of-each-other)
- [Who thinks first](#who-thinks-first)
- [When a rider is stuck](#when-a-rider-is-stuck)

[Other riders](Skatepark-riders) · [Skatepark](Skatepark) · [Documentation index](Home)

## Finding lines in any park

Skaters speak of a *line*: a run-up, and then over a ramp or along a ledge. The riders have to find such lines themselves, because you can [build](Skatepark-build) any park you like.

`Lines` ([lines.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/lines.h)) first feels the whole park from above and notes where the ground is level enough to roll. Then it takes every [piece](Skatepark#parts-made-of-pieces) of every part, and tries a line over it from each of its four sides. A line counts when there is a level place to start from, 2 to 8 m in front of it, and no step that is too high to jump. A route from one place to another goes over the level ground only, around what stands in the way.

A rider picks the line that was ridden least, by itself and by all together, with some chance in it. A line that keeps going wrong becomes less attractive. So every kind of part gets its turn, and a line that nobody can ride is left alone.

At a run-up the rider may point any way, even across the line. It tries the line all the same: whether it can still turn in time shows in the rehearsal that follows, where a failed try costs nothing you can see.

**A run-up that climbs** needs another plan. In a bowl the way to the edge goes uphill, so a rider cannot stop there first to line up. From up to 20 m away it plans the way there and the crossing in one go, at a gentle 1.5 to 3 m/s. The code calls such a line `uphill`: its run-up climbs more than 0.2 m per metre.

## First rehearse, then ride

A person who misjudges a jump falls. These riders try it out first, where nobody sees it:

```mermaid
flowchart TD
    Pick["Pick a line, or<br/>the way to one"] --> Rehearse["Ride it ahead of time,<br/>without a picture"]
    Rehearse --> Good{"No fall, not off the park,<br/>nobody in the way,<br/>and a stop at the end?"}
    Good -->|no| Pick
    Good -->|yes| Book["Book the path"]
    Book --> Ride["Ride exactly that"]
    Ride -->|"before it ends"| Pick
```

*Takeaway:* you only see plans that already went well once.

The rehearsal is the same `Rider` that you ride with, in the same park, and it gets nothing but `RideControls`: a direction, pop, trick and restart. So the riders have no other power than you have. What you see afterwards is the rehearsal, step for step.

Every plan ends in a stop on a place with room around it. After anything but a line, a way must also lead on from there. If a good ride only lacks a free place to stop, the rider keeps the ride and tries up to two other stops. While a rider carries out one plan, it is already working on the next, which takes over before that stop. If no new plan is ready in time, the old one still ends safely.

A part counts as ridden only when the rider goes over it on the line it planned. Rolling across it on the way to a run-up does not count.

## Keeping clear of each other

A plan that went well is booked in Kinetra's [`ReservationTable`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-reservations#the-bookings-a-reservation-table), which holds who is where at what moment. Two paths may cross, as long as the riders are not there at the same time. During a rehearsal a rider compares its own path with the bookings of all others, and drops the plan as soon as the two come too close. A rider counts as a disc with a radius of 0.45 m, with 0.1 m to spare between two of them. A stop needs more room, so that others can still get past. A path is booked in short straight pieces, and step by step where it bends too much for that.

## Who thinks first

All riders share [a fixed amount of thinking](Skatepark-riders#the-time-it-takes), so the order matters. A rider who has been held up for over a second goes first. Then comes whoever has not ridden a part yet, if there is a line to ride from there, and then the rest.

This head start lasts 5 seconds for each rider, so 40 seconds with eight, or until everybody has ridden a part. After that the most pressing plan goes first. Without that end, riders who cannot reach a part would keep the others from riding theirs.

## When a rider is stuck

A rider can be held up in two ways: it hardly moves any more, or it rolls about on a floor where there is nothing to ride.

**It hardly moves.** It is in a corner, or between others who all want to pass. When it has not come a metre further for a second, it thinks afresh from where it stands and tries simpler things:

- **Roll straight on,** 2 to 5 m forwards or backwards, if that way is free.
- **Make a short turning move.** If that ran off the floor, the next ones go the other way.
- **Ride a line** it happens to be lined up for, or roll to a free place nearby.

After about two seconds it may also go back to its own start, as you do with R.

**Its floor leads nowhere.** Take a bank that can be ridden one way only. A rider who goes over it may land on a floor where no line begins. It can still roll back and forth there, so it never stands still for long, and waiting would not show that it is lost. Such a rider goes back to its start as soon as it plans what comes next and finds no line to ride from where it is. No time is involved, because the reason is the floor and not the wait.

Three things keep this from catching a rider who gets on without help:

- **A booked ride is never cut short.** A rider who only crosses such a floor rides on.
- **Both places must lead nowhere:** the one where the new plan would begin, and the one where the booked ride stops. A place leads somewhere when a line begins on its floor, or when the rider could roll at a line from there.
- **The start must be better.** If no line begins on the floor of the rider's own start either, going back would not help, and it stays.

Going back is a plan like any other, so it has to wait while somebody else has booked the start. The rider keeps asking until the start is free, which takes some of the [shared thinking](#who-thinks-first).
