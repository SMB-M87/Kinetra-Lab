# Other riders in the skatepark

A park with only you in it feels empty. The lab can put other riders in it: they choose where to go, roll at a ramp, jump, turn around and stay out of each other's way. Nobody drew their routes, so they also ride a park that was never seen before. This page tells how to see them, how they find and plan a ride, and what they cannot do yet.

## Table of contents

- [Seeing them](#seeing-them)
- [Finding lines in any park](#finding-lines-in-any-park)
- [First rehearse, then ride](#first-rehearse-then-ride)
- [Keeping clear of each other](#keeping-clear-of-each-other)
- [When a rider is stuck](#when-a-rider-is-stuck)
- [The time it takes](#the-time-it-takes)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [Watching the riders](Skatepark-watch) · [Riding the skatepark](Skatepark-riding) · [Documentation index](Home)

## Seeing them

The best way is [WATCH](Skatepark-watch), which films them. In your own ride there are none unless you ask for them when you start the program, from 1 to 16:

```sh
./build-dev/kinetra_skatepark --riders 8
```

Then press C. The map shows them in blue and you in orange. From behind your board you do not see them.

A small park holds fewer than you ask for. A floor gets one rider for about every 40 m² of level ground. Of several floors the largest always gets riders, and another only from 100 m² on, because on a small one a rider cannot turn and get away. A park without level ground has no riders.

## Finding lines in any park

Skaters speak of a *line*: a run-up, and then over a ramp or along a ledge. The riders have to find such lines themselves, because you can [build](Skatepark-build) any park you like.

`Lines` ([lines.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/lines.h)) first feels the whole park from above and notes where the ground is level enough to roll. Then it takes every [piece](Skatepark#parts-made-of-pieces) of every part, and tries a line over it from each of its four sides. A line counts when there is a level place to start from, 2 to 8 m in front of it, and no step that is too high to jump. A route from one place to another goes over the level ground only, around what stands in the way.

A rider picks the line that was ridden least, by itself and by all together, with some chance in it. A line that keeps going wrong becomes less attractive. So every kind of part gets its turn, and a line that nobody can ride is left alone.

At a run-up the rider may point any way, even across the line. It tries the line all the same: whether it can still turn in time shows in the rehearsal that follows, where a failed try costs nothing you can see.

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

Every plan ends in a stop on a place with room around it. While a rider carries out one plan, it is already working on the next, which takes over before that stop. If no new plan is ready in time, the old one still ends safely.

## Keeping clear of each other

A plan that went well is booked in Kinetra's [`ReservationTable`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-reservations#the-bookings-a-reservation-table), which holds who is where at what moment. Two paths may cross, as long as the riders are not there at the same time. During a rehearsal a rider compares its own path with the bookings of all others, and drops the plan as soon as the two come too close. A rider counts as a disc with a radius of 0.45 m, with 0.1 m to spare between two of them. A stop needs more room, so that others can still get past.

## When a rider is stuck

A rider can end up in a corner, or between others who all want to pass. When it has not come a metre further for a second, it tries simpler things first: roll to a free place nearby, or wriggle back and forth. After about two seconds it may also go back to its own start, as you do with R.

## The time it takes

Trying plans is nearly all of the work; carrying one out costs next to nothing. All riders together therefore get a fixed amount of thinking in each step of the ride. It is counted in rehearsed steps with a price, and never by the clock. That is why the same park, number of riders and seed give the same ride on every machine.

The aim is 1 ms per frame on average, and at most 5 ms in one step. This was measured for the simulation alone, in the standard park, with the web build in Node on a shared machine of 2.1 GHz:

| Riders | Average per frame | Slowest step that comes back in every run |
| --- | --- | --- |
| 4 | 0.93 to 0.97 ms | 5.05 to 7.6 ms |
| 8 | 1.09 to 1.20 ms | 6.5 to 7.4 ms |

*Takeaway:* four riders stay within the average, eight do not, and both have single steps that take too long.

So WATCH opens with four. Nobody has measured a phone.

## Invariants and contracts

- **`Riders` makes its first plans in the constructor,** while the park loads. In the standard park eight riders take about a quarter of a second.
- **It belongs to one park.** After a change, make a new one. The lab does that when you go from BUILD back to the ride, so the riders begin again.
- **`step` works with no riders too,** as in an empty park.
- **`count` may be lower than what you asked for.**
- **`fingerprint` is equal for equal rides.** The tests compare two runs with it.
- **`scene` has no trees and houses.** A rehearsal stops at the edge of the park, so no rider reaches them, and leaving them out saves time.

The budget and its prices are at the top of [riders.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/riders.cpp). Another value changes every ride, so judge it over many seeds. A smaller budget makes riders stand still longer.

## Known limits

- **They do not see you.** In your own ride they can ride straight through you.
- **They do no tricks,** only jumps.
- **Some stand still too long.** The aim is that nobody stays within one metre for more than 5 seconds. In the ten [built parks](#tests) that failed in 1 of 150 rides of two minutes, with 5.65 seconds: others had booked paths over the start that the rider wanted to go back to. It can also happen on a narrow strip, or where several riders share one part. In 80 random, crowded parks the longest stay was 4.6 seconds.
- **Some riders ride no part.** In two minutes that was 14 of 1050 riders in the built parks, 9 of them in the park with a bowl, and 4 of 48 with sixteen riders in the standard park. Some parts have no line, such as a bowl whose sides are too high to jump, so all riders share the few parts that do. Others may then have booked the place each time a rider wants it. In a longer run, too, a kind of part may stay unridden.
- **The prices are out of date.** They were fitted to an older version of the engine's board. A step that costs more than its price shows up as a slow one.

## Tests

`riders_tests.cpp` checks lines, starts and that a rider has no more power than its controls. `riders_soak_tests.cpp` lets riders loose for up to ten minutes, in the standard park and in parks of random parts, and refuses a fall, a touch and a long stay.

A park that a person builds is neither of those. So [built_parks.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/tests/built_parks.h) makes ten with the builder, from a small yard to the most parts a park may have. `built_parks_soak_tests.cpp` rides each for two minutes with as many riders as [WATCH](Skatepark-watch#how-many-riders) has room for there. It refuses a fall, a touch and a rider on the grass, and prints the longest stay of one ride per park.

It also counts the riders who rode no part, over five seeds. Seven parks allow none. The yard, the park with quarters all around and the bowl have few lines, so they allow 1, 2 and 3 in the five rides together. Those limits are exact counts: any change to the ride can shift them without making it worse on average. When one fails, count over more seeds and look for the cause before you touch the limit.

The long runs carry the label `soak`. Those in the built parks are in the program of WATCH, which the last line starts:

```sh
ctest --preset dev -R '^kinetra_skatepark(_riders)?:'
ctest --preset dev -R '^kinetra_skatepark_watch_soak:.*built parks'
```
