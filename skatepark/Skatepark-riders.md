# Other riders in the skatepark

A park with only you in it feels empty. The lab can put other riders in it: they choose where to go, roll at a ramp, jump, turn around and stay out of each other's way. Nobody drew their routes, so they also ride a park that was never seen before. This page tells how to see them, what they cost, what they cannot do yet and how they are tested.

## Table of contents

- [Seeing them](#seeing-them)
- [How they ride](#how-they-ride)
- [The time it takes](#the-time-it-takes)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

Subpage: [How they find and plan a ride](Skatepark-riders-planning)

[Skatepark](Skatepark) · [Watching the riders](Skatepark-watch) · [Riding the skatepark](Skatepark-riding) · [Documentation index](Home)

## Seeing them

The best way is [WATCH](Skatepark-watch), which films them. In your own ride there are none unless you ask for them when you start the program, from 1 to 16:

```sh
./build-dev/kinetra_skatepark --riders 8
```

Then press C. The map shows them in blue and you in orange. From behind your board you do not see them.

A small park holds fewer than you ask for. A floor gets one rider for about every 40 m² of level ground. Of several floors the largest always gets riders, and another only from 100 m² on, because on a small one a rider cannot turn and get away. A park without level ground has no riders.

## How they ride

Each rider picks a [line](Skatepark-riders-planning#finding-lines-in-any-park), a run-up and then a part, and [rehearses it](Skatepark-riders-planning#first-rehearse-then-ride) ahead of time without a picture. Only a plan that went well is ridden, and its path is [booked](Skatepark-riders-planning#keeping-clear-of-each-other), so that others stay out of the way. A rider who is [held up](Skatepark-riders-planning#when-a-rider-is-stuck) tries simpler moves to get going again.

## The time it takes

Trying plans is nearly all of the work; carrying one out costs next to nothing. All riders together therefore get a fixed amount of thinking in each step of the ride. It is counted in rehearsed steps with a price, and never by the clock. That is why the same park, number of riders and seed give the same ride on every machine.

The aim is 1 ms per frame on average, and at most 5 ms in one step. In the standard park, with the web build in Node on a shared machine of 2.1 GHz, four riders were measured just under that average and eight just over it.

A single step can take much longer than the average, mostly when a rider searches a route in it. In rides of two minutes over eight seeds, with four and with eight riders, no step took more than 5 ms in each of three runs. The slowest came to 4.9 ms, so there is little room left, and a single run can still show a step above the limit. Before you call a step slow, time the same ride three times, with nothing else running, and take its lowest time.

So WATCH opens with four. Nobody has measured a phone.

## Invariants and contracts

- **`Riders` makes its first plans in the constructor,** while the park loads. In the standard park eight riders take about a quarter of a second.
- **It belongs to one park.** After a change, make a new one. The lab does that when you go from BUILD back to the ride, so the riders begin again.
- **`step` works with no riders too,** as in an empty park.
- **`count` may be lower than what you asked for.**
- **`fingerprint` is equal for equal rides.** The tests compare two runs with it.
- **`scene` has no trees and houses.** A rehearsal stops at the edge of the park, so no rider reaches them, and leaving them out saves time.

The budget and its prices are at the top of [riders.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/riders.cpp). Another value changes every ride, so judge it over many seeds, and [not on those of the check](#long-stays). A smaller budget makes riders stand still longer.

## Known limits

- **They do not see you.** In your own ride they can ride straight through you.
- **They do no tricks,** only jumps.
- **Some stand still too long.** The aim is that nobody stays within one metre for more than 5 seconds. Longer stays are rare, not impossible: others may have booked the way out, or the start that the rider wants to go back to.
- **A rider may ride no part.** In the measured runs of the built parks everybody rode one within two minutes. That is a count and no guarantee. With sixteen riders in the standard park some can still miss out, and a part without a line is ridden by nobody. In a longer run, too, a kind of part may stay unridden.
- **The prices are out of date.** They were fitted to an older version of the engine's board. A step that costs more than its price shows up as a slow one.

## Tests

`riders_tests.cpp` checks lines, starts and that a rider has no more power than its controls. `riders_soak_tests.cpp` lets riders loose for up to ten minutes, in the standard park and in parks of random parts, and refuses a fall and a touch, and in most cases a long stay.

A park that a person builds is neither of those. So [built_parks.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/tests/built_parks.h) makes ten with the builder, from a small yard to the most parts a park may have. `built_parks_soak_tests.cpp` rides each for two minutes with as many riders as [WATCH](Skatepark-watch#how-many-riders) has room for there. It refuses a fall, a touch, a rider on the grass and a stay over 5 seconds. Over five seeds it also refuses a rider who rode no part.

These are exact counts on a few seeds: any change to the ride deals the riders anew, and can shift them without making it worse on average. When one fails, count over more seeds and look for the cause before you touch the limit.

### Long stays

One stay over 5 seconds at one seed says little, for the same reason. `stays_soak_tests.cpp` therefore counts them over many rides:

| Rides | Seeds | With a stay over 5 s, at most |
| --- | --- | --- |
| Eight riders in each of the ten built parks, two minutes | 31 to 60 | 3 of 300 |
| Three riders who share one bump, one minute | 601 to 1200 | 6 of 600 |

*Takeaway:* a rare long stay is allowed, a habit is not.

No ride may have a stay over 7 seconds, a fall, a touch or a rider without a part. Tune the riders' values on the seeds below these only, or the check no longer tells anything about other rides. It counts in a release build on Linux; elsewhere it is skipped.

### Running them

The long runs carry the label `soak`. Those in the built parks are in the program of WATCH, which the second line starts. The third counts the long stays, which takes many minutes:

```sh
ctest --preset dev -R '^kinetra_skatepark(_riders)?:'
ctest --preset dev -R '^kinetra_skatepark_watch_soak:.*built parks'
ctest --preset release -R '^kinetra_skatepark_stays:'
```
