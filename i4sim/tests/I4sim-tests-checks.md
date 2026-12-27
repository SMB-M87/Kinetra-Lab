# Five questions about i4sim, asked after every change

Some questions about i4sim come back with every change to the engine or the factory. Does the result depend on how finely we cut the time? Does the guarantee against contacts really hold? Is that one policy still worth having? Is a new default better than the old one? For each there is an experiment that answers it. This page explains the five, with their latest answer.

## Table of contents

- [Convergence checks](#convergence-checks)
- [Guarantee check](#guarantee-check)
- [Mutation check](#mutation-check)
- [Departure check](#departure-check)
- [Default check](#default-check)

[i4sim's tests](I4sim-tests) · [Running i4sim's experiments](I4sim-tests-experiments) · [Documentation index](Home)

All of them run the five floors of the standard experiment for ten minutes per seed, after a minute of warming up, unless stated otherwise. *Not worse* and *equivalent* are used in the sense of the [gates](Tools-bench#gates) of the experiment tool. Tables per floor and older figures are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements).

## Convergence checks

**The question.** A simulation cuts time into steps. With infinitely small steps it would be exact, but endlessly slow. If the results are good, they should hardly change when the steps get smaller. So: does the factory at 400 and 800 steps per second give the same answers as at 1600?

**The gates.** Three things have to hold against 1600 steps per second:

- the time in which steering lets movers touch is *not worse*: at most 0.05 seconds per run more, or 10 %, whichever is larger;
- products per hour are equal within 1 %;
- waiting is equal within 20 %. That is wide, because waiting differs so much from seed to seed that thirty seeds cannot show less. Twice as much would still be noticed.

The default, 200 steps, is measured too, but has no gate. It is a compromise between speed and precision, and you should know how large the difference is.

**The latest result.** Improved steering passes everything at 400 and 800: products differ by 0.1 %, waiting by less than 3 %. Reciprocal steering has no cuts at any step, but its products and waiting differ too much between seeds to decide: *inconclusive*. At 200 steps improved steering is *worse* on the first gate: 0.054 seconds per run against 0.014.

Files: `convergence.json` for improved, `convergence-reciprocal.json` for reciprocal, and the same two with `-200` for the report on the default step. `convergence-profiles.json` reports on the other profiles.

## Guarantee check

**The question.** [Guaranteed avoidance](I4sim-safety#guaranteed-avoidance) promises that movers never touch, without the safety stop as a net. Is that so, and what does it cost?

**The gates.**

- No contact and no cut worth mentioning, in *any* run. An average is not good enough for a guarantee: a single contact in one of six hundred runs makes it fail.
- Products per hour *not worse* than with the safety stop, within 1 %. At 1600 steps per second the limit is 2 %, measured with sixty seeds. There one floor, `8640x4800`, loses a little, and even with sixty seeds a limit of 1 % could not be decided. No contacts at the price of a small loss was accepted.

**The latest result.** It passes at every step length. There were no contacts in any run.

| Steps per second | Products per hour, against the safety stop |
| --- | --- |
| 200 | +1.2 % |
| 400 | +1.2 % |
| 800 | +1.3 % |
| 1600 | −0.1 % [−1.9, +1.2] |

The price is waiting: between 49 % and 97 % more. Movers brake for each other earlier. On the busiest floor, `8640x4800`, that shows most. This is why the guarantee is off by default.

Files: `guarantee.json` and `guarantee-1600.json`, measured on 2026-12-05.

## Mutation check

**The question.** The guarantee check passes. But would it fail if the guarantee were broken? A check that never fails proves nothing.

**How.** Two faults are built in on purpose, which only an experiment can turn on:

- `drop_hard_constraint` leaves out the most important limit in each calculation, the one with the least room left;
- `minimax_relaxation` lets the hard limits be given up when nothing fits, as if they were ordinary ones.

The same runs are then done three ways: with the guarantee, and with each of the two faults. The first has to pass, the other two have to fail.

**The latest result.** As required, at every step length. With a fault, movers spend between 24 and 197 seconds per run in contact, almost always with a wall. Because the file contains variants that fail, the command ends with exit code 1. That is the good outcome here.

The full version, `guarantee-mutation.json`, has 1,500 runs and is started by hand. CTest runs a small one of about 11 seconds, `kinetra_bench_guarantee_mutation:i4sim`, on two floors with two seeds. Measured on 2026-12-05.

## Departure check

**The question.** The policy [departure check](I4sim-parking#departure-check) lets a mover wait when the way out of its parking place is blocked. When it was made, it raised the number of products and cut waiting by about 40 % under reciprocal steering. After that other remedies were added that solve the same jams. Is it still worth keeping?

**How.** Each steering profile runs with the policy and without it.

**The latest result.** Without the policy, compared with the same factory with it:

| Profile | Touching or nearly | Products per hour | Waiting | Movers stuck at the end |
| --- | --- | --- | --- | --- |
| Reciprocal | +0.7 % [−3.8, +5.8] | +0.1 % [−0.3, +0.4] | −2.9 % [−5.8, 0.0] | 13 against 7 |
| Improved | +43 % [−8, +108] | 0.0 % [−0.4, +0.3] | +58 % [+4, +147] | 3 against 2 |

The number of products no longer changes. For reciprocal steering the verdict is *inconclusive*; for improved steering leaving it out is *worse*, because of the waiting.

That average comes from a few bad runs. On the floor `1680x960+`, seed 27, movers wait 269 seconds in total without the policy and 11 with it, and 37 products are finished instead of 44. The policy does nothing on most days and prevents a jam on a few. So it stays, as an option that is off by default.

Files: `departure-check.json` and `departure-check-improved.json`.

## Default check

**The question.** i4sim starts with improved steering and the safety stop. A new default is planned: [guaranteed avoidance](I4sim-safety#guaranteed-avoidance), [planned routes](I4sim-planning-routes), [shared parking places](I4sim-parking-demand) and [ties by the direction of travel](I4sim-tests-metamorphic#ties-by-the-direction-of-travel). Is it good enough? No default has changed yet.

**The latest result** (2026-12-27, thirty seeds). The new default meets every requirement:

| Requirement | Result |
| --- | --- |
| No contact in any run, at 200, 400, 800 and 1600 steps per second | None in 600 runs |
| Products against today's default: not worse, within 1 % | +8.7 % [+8.3, +9.0], and more on every floor |
| Products against plain A\*: better; against HEAT A\*: not worse | +57.1 % [+45.2, +71.7]; +13.1 % [+12.5, +13.8] |
| Waiting against plain A\*: better | −93.8 % [−104.8, −84.6] |
| Longest standstill: at most 10 seconds | 8.6 |
| Longest ring of waiting movers: at most 1 second | 0.375 |
| No two plans closer than the clearance | None in 150 runs |
| Ticks per second on `8640x4800`: at least 75 % of plain A\*'s | 81.0 % [79.0, 83.0] |
| Each fault of the [mutation check](#mutation-check) is noticed | Yes, at every step length |

Plain A\* jams on `4320x2400`, and most of the gain on it comes from there. The smallest gain on a floor is 3.4 %. With every start shifted a hair, or with `8640x4800` turned by a half, the answers are the same.

**What is worse than today's default.** Movers wait 30.1 % longer [24.0, 36.0], 43 seconds per goal hour against 33. That comes from the three large floors, most of all from two: 49.9 against 20.7 on `8640x4800`, and 90.4 against 41.7 on `4320x2400`. The simulation also computes 42.0 % fewer ticks per second. No requirement covers these two, so whoever decides on the default has to weigh them.

**What the switch-over still needs.** Meeting these requirements is not enough. With the new default forced on, 37 of 467 tests of floor changes, the editor and the report fail. Ten or so were looked into. Most of those are written for the old default, and one shows a real fault of the guarantee: a mover sent to a spot beside a new wall stops 2 millimeters short and never ends its trip. The other 27 or so are open.

**What it does not show.** These runs have no closed aisles, breakdowns or goals set by hand. With them movers can still touch in spite of the guarantee, because one that gets a route again drives on at its old speed. That happened in 3 of 1,320 random runs without planned routes, and in an earlier version in 2 of 300 with them. It has to be repaired before the default changes.

Files: `default.json`, and `default-shifted.json`, `default-turned.json`, `default-steps.json` and `default-mutation.json` for the variations.
