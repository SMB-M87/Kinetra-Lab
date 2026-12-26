# What a run of i4sim measures

When is one factory better than another? More products per hour, certainly. But not if the movers scrape past each other to get there. This page explains what an experiment counts in every run, in which order the numbers decide, and what must be true of every run whatever its settings.

## Table of contents

- [What decides](#what-decides)
- [Waiting](#waiting)
- [What a wait is behind](#what-a-wait-is-behind)
- [Contacts and cuts](#contacts-and-cuts)
- [The other columns](#the-other-columns)
- [Invariants](#invariants)

[i4sim's tests](I4sim-tests) · [Running i4sim's experiments](I4sim-tests-experiments) · [Documentation index](Home)

## What decides

Three numbers judge a variant, one after the other. Only if the first shows no difference does the second count, and so on:

| Order | What | Better | Margin |
| --- | --- | --- | --- |
| 1 | Seconds in which steering would have let movers touch, or did (`steering_contact_s`) | Lower | None |
| 2 | Products per hour (`products_per_hour`) | Higher | 1 % |
| 3 | Seconds waiting per hour in which a mover had a goal (`waiting_s_per_goal_h`) | Lower | 5 % |

The order is a statement about what matters. A profile that makes more products by relying on the safety stop is not a better profile. The [verdict rule](Tools-bench#the-verdict-rule) tells when a difference counts as real.

All three are in seconds or per hour, and not in ticks. A cut that lasts a tenth of a second is 20 ticks at 200 steps per second and 160 ticks at 1600. In ticks, the finer step would look eight times worse for the same event.

Everything in the first minute is left out of the last two if the experiment has a warm-up.

## Waiting

A mover waits when it has a goal and gets nowhere. How do you measure "nowhere"? Looking at its speed does not work: a mover that shakes back and forth has speed and does not move on.

So i4sim looks at how far it has come. Time is cut into windows of 0.1 seconds. If a mover has a goal, is more than 10 millimeters away from it during the whole window, and has moved at most 1 millimeter from beginning to end, that window counts as waiting. In `runs.csv` this is `waiting_mover_s`, summed over all movers. `active_goal_mover_s` is the time in which movers had a goal, and so could wait at all.

## What a wait is behind

A mover that waits for its turn at a station is no problem. One that waits in a ring of four is. So every window of waiting gets a cause, found by following [who waits for whom](I4sim-planning#who-waits-for-whom) to the end. If several fit, the first in this table counts:

| Column | The wait is behind |
| --- | --- |
| `cycle_wait_mover_s` | Movers that wait for each other in a ring |
| `seal_wait_mover_s` | A free, broken or held mover that stands still |
| `turn_wait_mover_s` | A mover with a product that waits for its turn |
| `processing_wait_mover_s` | A mover that is being served |
| `congestion_wait_mover_s` | A mover on its way |
| `unnamed_wait_mover_s` | No other mover |

`longest_standstill_s` is the longest time one mover stood still. `wait_cycles` and `seals` count how often a ring or a seal closed, `late_` how many of them lasted over a second, and `longest_` the longest. One ends when a mover in it gets 10 millimeters further or has another goal. The columns that end in `_timers` count how often a timer set off a remedy, and `empty_travel_m` is the way driven without a product.

The columns that begin with `plan`, and `planned_conflicts`, are about [routes planned in time](I4sim-planning-routes#when-a-plan-is-made-again). They are 0 unless a variant asks for `planOnly` or `reservations`.

## Contacts and cuts

The [safety stop](I4sim-safety) shortens a step that would make movers touch. Counting those cuts tells how well the steering does by itself. A few names are needed to keep the kinds apart:

| Column | Meaning |
| --- | --- |
| `safety_cuts` | Every shortened step, in ticks per mover |
| `negligible_cuts` | Of those, the ones of at most 2 mm/s: a mover that already stands flush, moved a hair by rounding |
| `safety_stop_ticks` | The rest, so `safety_cuts` minus `negligible_cuts` |
| `safety_stops` | How many times such a stop began |
| `border_stop_ticks` | Of the stop ticks, those caused by a wall |
| `infeasible_stop_ticks` | Of the stop ticks, those in which reciprocal steering had found no speed that fits |
| `contacts`, `contact_ticks` | Contacts that began, and how long pairs touched |
| `contact_episodes` | Contacts of one pair, taken together when less than 500 ticks lie between them |
| `border_contact_ticks` | Of the contact ticks, those with a wall |

The first of the three deciding numbers is `safety_stop_ticks` plus `contact_ticks`, in seconds. The negligible cuts are left out because they are most of all cuts, up to 99.5 % under original steering, and say nothing about the steering.

Two columns exist for [guaranteed avoidance](I4sim-safety#guaranteed-avoidance) and reciprocal steering. `infeasible_solves` counts the ticks in which a mover found no speed that satisfies everything. `unguarded_solves` counts the ticks in which a pair was already closer than the guarantee allows.

## The other columns

| Column | Meaning |
| --- | --- |
| `completed`, `ticks` | Finished products, and the ticks that were run |
| `stuck_movers`, `stuck_at_end` | Movers that at least once went 10 seconds without getting 10 millimeters closer; those still stuck at the end |
| `passing_plans`, `passing_cancelled`, `passing_contacts` | [Passing](I4sim-passing) plans made, plans that did not complete, contacts during one |
| `turning_per_meter`, `peak_curvature` | How much a mover turns per meter on a route, and how sharp its sharp turns are |
| `path_length_ratio`, `measured_legs` | How long its way to a goal was against the straight line, and how many arrivals that counts; if the goal changed on the way, it does not count |
| `smoothing_fallbacks` | Always 0, because i4sim does not smooth its routes |
| `acceleration_change` | All changes in acceleration added up; high means nervous steering |
| `events`, `event_log` | Only with `--events`: how many there were, and a check on their content |

`mode` is the variant and `blueprint` the floor. The [motion benchmark](I4sim-tests-experiments#the-motion-benchmark) uses the same names, and adds `elapsed_ms` and `ticks_per_second`, which depend on the machine.

In a report the ticks are converted to seconds, and the reasons for stops and contacts are shown apart, for example `pair_stop_mover_s` for stops caused by another mover and `border_stop_mover_s` for those caused by a wall. All of these describe. They do not decide.

## Invariants

Some things must hold in every run, whichever policy is on. They are checked after every tick of every experiment:

- **Nobody overlaps.** With the safety stop on, no two movers touch and no mover touches a wall. With it off a contact is not a mistake but a measurement.
- **Nobody moves impossibly.** Every position and speed is a real number, every mover is on the floor, and nobody goes faster or accelerates harder than allowed. A mover that was just pushed apart from another may exceed that for one tick.
- **Nothing disappears.** Every product that was ordered is either open or finished. A mover and its product know each other, and a product stands in at most one queue.

They are compared with the settings that were *asked for*. If a mistake in the code turned the safety stop off, the simulation itself would think that contacts are allowed, but the check would not.

`overlap_violations`, `motion_violations` and `conservation_violations` count what went wrong, and `first_violation_tick` tells where to look. On the standard experiment they are all zero. To be sure that the check works, a fault was built in that skipped the safety stop every 500th tick, and it was caught. The tests of the adapter also seed a violation of the first two rules. The third cannot be seeded, because no setting can break it.

The checks cost about a tenth of the time, and they cannot be turned off, not even to measure speed. That a run does not depend on the number of threads is not checked in every run, but by a separate test. The code is in [invariants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/include/i4sim/testing/invariants.h).
