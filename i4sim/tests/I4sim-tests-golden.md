# i4sim runs pinned to one line

You tidy up some code and are sure that it does nothing different. How do you prove that for a factory with dozens of movers and tens of thousands of ticks? By running it before and after, and comparing one line of text. i4sim keeps such a line for a number of runs. This page explains what is in it, and when you may change it.

## Table of contents

- [What a line holds](#what-a-line-holds)
- [When a line changes](#when-a-line-changes)
- [Passing under pressure](#passing-under-pressure)
- [The same with smaller steps](#the-same-with-smaller-steps)
- [What the lines do not reach](#what-the-lines-do-not-reach)

[i4sim's tests](I4sim-tests) · [i4sim](I4sim) · [Documentation index](Home)

## What a line holds

`golden_tests.cpp` runs a fixed set of factories, each with a fixed seed: the default settings, the policies, the steering profiles, the small traffic scenes, and some runs in which special events occur, for example without the safety stop.

After each run it writes one line. The first part is readable: ticks, products, contacts and other counts. The last part is a *fingerprint*, a number of 64 bits. The position and speed of every mover after every tick are stirred into it. If one mover in one tick stands somewhere else, even by the smallest amount a `float` can hold, the fingerprint is different.

For runs that are about events, the event log is stirred in too. A contact that falls one tick later then shows, even if the movers drove the same way.

That line has to equal the one in the test. The two parts work together: if only the fingerprint differs, some arithmetic or an order changed. If the counts differ too, the factory behaves differently.

## When a line changes

**You were restructuring.** Then no line may change. If one does, you did change something. Look for calculations that were put in another order, or for movers that are handled in another order.

**You changed behavior on purpose.** Then the lines should change. Print the new ones, put them in the test, and explain in the commit why they are different:

```sh
KINETRA_PRINT_GOLDEN=1 ./build-release/kinetra_i4sim_golden_tests
KINETRA_PRINT_GOLDEN=1 ./build-release/kinetra_i4sim_pressure_tests
```

Look at the counts before you accept a new line. A change that was meant to make a corridor safer and halves the number of products shows up right there.

The fingerprint depends on exact arithmetic. Debug and Release give the same, as long as the compiler is not allowed to take shortcuts with floating-point numbers (`-ffast-math`).

## Passing under pressure

[Passing head-on](I4sim-passing) works well when there are only two. `pressure_tests.cpp` makes it hard on purpose, under reciprocal and improved steering:

- one mover against two that come toward it;
- a mover that drives across the lanes of a pair;
- a mover that stops exactly where one of the pair wants to end;
- two pairs at the same time;
- two movers in a narrow aisle.

A test like this can become worthless unnoticed. If a change makes the movers arrive a little earlier, they may no longer get in each other's way at all, and then the test passes because nothing happens. So each case first checks that its situation really occurs. Only then does it require that nobody touches, that everybody reaches its goal, and that nobody is stuck. After that it compares its line. The [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure) describes the five.

## The same with smaller steps

The lines are made with the default step of 5 milliseconds. They would not notice a rule that secretly counts ticks instead of seconds, because at that step the two are the same.

So a second case runs each pressure scenario at 200, 400, 800 and 1600 steps per second. From 400 on, the runs have to agree with each other:

- the same passing plans;
- arrival within 0.05 seconds of each other;
- the closest distance between two movers within 4 millimeters. That is how far two movers approach each other in one default step at full speed: 2 millimeters each.

At 200 steps the run is reported and not compared, but there too nobody may touch or get stuck. One mover in the stopping scenario is allowed half a second, for a [reason of its own](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#review). The same question for whole factories is answered by the [convergence checks](I4sim-tests-checks#convergence-checks).

## What the lines do not reach

A line guards only what happens in its run. These do not occur in any of them:

- the golden runs do not notice when exactly the heatmap is refreshed, nor a passing plan that is cancelled because both movers stand still;
- the pressure scenarios do not touch the time after which a stall counts, how long a pair waits before it tries again, how finely a lane is checked, or the reaction time in the traffic rules.

If you change one of these, write a case for it first.
