# Demo measurement history

*Moved from [`docs/wiki/Demo-measurement-history.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/docs/wiki/Demo-measurement-history.md) at commit ac5778a.*

The dated measurements of Demo's experiments, each with what it showed at the time. These are logs: what each experiment checks, how to run it and its latest result are in [Demo's test guide](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/tests/README.md#experiments). Moved out of Demo's guide by [#842](https://github.com/SMB-M87/Kinetra-Lab/issues/842).

## Convergence after #244 (2026-12-04)

Measured on 2026-12-04 after #244's last step (Linux, GCC, Release, 1,200 runs):

| Ticks per second | Tier 1 | Contact episodes (gate, 20 %) | Legs per minute (gate, 1 %) | Waiting (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| 60 | 0 against 0 | −23.6 % [−33.6, −13.4], inconclusive | +0.5 % [−0.3, +1.4], inconclusive | +44.8 % [+19.1, +68.7] | **inconclusive** |
| 120 | 0 against 0 | −15.6 % [−25.5, −6.0], inconclusive | −0.2 % [−0.9, +0.6], equivalent | +13.7 % [−13.2, +40.3] | **inconclusive** |
| 240 | 0 against 0 | −8.5 % [−17.7, +0.9], equivalent | −0.2 % [−0.9, +0.6], equivalent | +1.5 % [−20.1, +17.4] | **equivalent** |

At 120 the contact gate is inconclusive by Maze, Bottleneck and Chaos, with one or two episodes a run; on 100 other seeds (101–200) 120 is *equivalent* to 480 on every gate, contact −0.3 % [−5.0, +4.5]. What still differs, each with its replay (`kinetra_bench run labs/demo/experiments/convergence.json --variant V --scenario S --seed N --events`):

- **Doorway** completes the rounds of 480 at every rate (41.97 against 42 legs at 60). Avoidance pushes an agent off its route before the door at 60; it plans again from where it stands instead of steering into the frame ([a tick](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/README.md#a-tick)). Letting every route agent avoid terrain locally was measured and rejected: it slowed every rate to 36 legs.
- **Fleet and Swarm's legs** are a formation's arrivals between two commands a quarter second apart, a race against the next command decided by milliseconds: Fleet +1.2 % at 120 in every seed, +4.2 % at 60, from semi-implicit Euler's lead of about half a tick under acceleration (a leg takes 0.1857, 0.1874, 0.1878 and 0.1885 s on average at 60, 120, 240 and 480); Swarm −3.9 % [−7.7, −0.3] at 120. Pooled over the nine scenarios with legs they cancel.
- **Contact episodes fall at coarse ticks** in Maze, Bottleneck and Chaos (−33 % to −54 % at 60), probably because the observer reads the bodies after each tick only, and a touch that begins and ends between two readings is not seen.

## Paths: Demo's choice and every method (2026-12-04)

[paths.json](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/experiments/paths.json), today's routes against Demo's choice, measured on 2026-12-04 (Linux, GCC, Release, 30 seeds of 60 s): every gate passes.

| Gate | Change, 95 % interval | Verdict |
| --- | --- | --- |
| Turning per unit on routes, *better* beyond 5 % | −8.7 % [−9.3, −8.2] | *better* |
| Peak curvature on routes, *better* beyond 10 % | −12.4 % [−13.1, −11.7] | *better* |
| Path length per leg | −0.9 % [−1.0, −0.8] | *not worse* |
| Tier 1 | 0 against 0 | *not worse* |
| Contact episodes | −6.8 % [−17.4, +3.3] | *not worse* |
| Legs per minute | +6.5 % [+5.9, +7.0] | *not worse* |

Waiting by displacement falls 76 %. Per scenario, today's routes → Demo's choice, the means over the seeds:

| Scenario | Turning (rad per unit) | Peak curvature (rad per unit) | Path length per leg | Contact episodes, interval of the difference | Legs per minute |
| --- | --- | --- | --- | --- | --- |
| Maze | 0.297 → 0.240 | 1.264 → 0.802 | 1.549 → 1.511 | 0.90 → 1.33 [−0.13, +0.97] | 22.5 → 24.0 |
| Doorway | 0.056 → 0.048 | 0.317 → 0.190 | 1.012 → 1.007 | 0 → 0 | 42.0 → 42.0 |
| Corridor | 0.033 → 0.028 | 0.095 → 0.122 | 1.004 → 1.002 | 0 → 0 | 48.0 → 60.0 |
| Crossing | 0.009 → 0.009 | 0.027 → 0.027 | 1.001 → 1.001 | 0 → 0 | 66.0 → 66.0 |
| Circle | 0.060 → 0.060 | 0.340 → 0.340 | 1.044 → 1.044 | 0 → 0 | 96.0 → 96.0 |
| Bottleneck | 0.159 → 0.107 | 1.194 → 0.729 | 1.092 → 1.047 | 8.07 → 5.13 [−4.23, −1.53] | 68.0 → 79.9 |
| Chaos | 0.139 → 0.148 | 1.129 → 1.165 | 1.075 → 1.077 | 1.43 → 1.63 [−0.43, +0.80] | 433.8 → 434.2 |
| Fleet | 0.419 → 0.424 | 1.912 → 1.877 | 1.004 → 1.004 | 0 → 0 | 2021.1 → 2065.1 |
| Swarm | 0.250 → 0.261 | 1.036 → 1.038 | 1.001 → 1.001 | 8.40 → 9.23 [−0.80, +2.27] | 3177.8 → 3491.5 |
| Terrain, 24 agents | no routes | no routes | no legs | 2.67 → 2.67 | no legs |

Turning falls where the route decides it, in Maze, Doorway, Corridor and Bottleneck; Crossing and Circle plan straight routes, and in Fleet, Swarm and Chaos agents turn on their routes by avoidance and by their scripts' quarter-second legs, so the pooled gain stays below the design's 10 %, and the gate asks 5 %. No scenario has more contact episodes beyond its interval; Maze, Chaos and Swarm have more on average, within it.

Every method, each with Demo's visible route target and with pure pursuit, by [paths-methods.json](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/experiments/paths-methods.json) (2026-12-04, 3,900 runs, 400 s), against today's routes, pooled; the last column names the scenarios whose contact episodes rise beyond their interval:

| Method | Turning | Peak curvature | Path length | Contact episodes | Legs per minute | Fallbacks per run | More contact |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `shortcut` | 0.0 % | 0.0 % | 0.0 % | 0.0 % | 0.0 % | 0 | — |
| `funnel` | +1.0 % [+0.4, +1.7] | +1.7 % [+0.8, +2.7] | 0.0 % | +4.8 % [−7.5, +16.6] | −5.1 % [−6.1, −4.2] | 113 | Chaos |
| `catmull_rom` | −1.9 % [−2.5, −1.2] | −7.2 % [−8.1, −6.4] | −0.2 % | +11.5 % [−2.5, +25.9] | +0.8 % [−0.1, +1.7] | 5 | — |
| `funnel_catmull_rom` | −1.9 % [−2.5, −1.3] | −6.9 % [−7.8, −6.1] | −0.3 % | +11.0 % [−1.1, +23.1] | +1.0 % [+0.2, +1.8] | 121 | Bottleneck, Chaos |
| `chaikin` | −3.3 % [−3.9, −2.8] | −3.8 % [−4.5, −3.2] | −0.3 % | +3.3 % [−10.6, +16.9] | +0.6 % [−0.2, +1.3] | 35 | — |
| `fillet` | −1.1 % [−1.7, −0.6] | −1.2 % [−1.9, −0.3] | −0.2 % | +7.0 % [−6.4, +21.7] | 0.0 % [−0.8, +0.7] | 0 | — |
| `none`, pursuit | −6.1 % [−6.7, −5.4] | −10.0 % [−10.8, −9.2] | −1.2 % | −21.6 % [−36.5, −7.8] | +0.1 % [−0.6, +1.0] | 0 | — |
| `shortcut`, pursuit | −6.1 % [−6.7, −5.4] | −10.0 % [−10.8, −9.2] | −1.2 % | −21.6 % [−36.3, −7.9] | +0.1 % [−0.6, +1.0] | 0 | — |
| `funnel`, pursuit | −5.3 % [−5.9, −4.7] | −8.0 % [−8.9, −7.1] | −1.2 % | +2.6 % [−13.4, +18.0] | +4.1 % [+3.0, +5.2] | 138 | Maze |
| `catmull_rom`, pursuit | −10.3 % [−10.8, −9.8] | −13.4 % [−14.1, −12.6] | −0.4 % | −10.2 % [−23.9, +2.6] | +6.0 % [+5.2, +6.8] | 4 | Maze |
| **`funnel_catmull_rom`, pursuit** | −8.7 % [−9.3, −8.2] | −12.4 % [−13.1, −11.7] | −0.9 % | −6.8 % [−22.2, +7.3] | +6.5 % [+5.7, +7.3] | 112 | — |
| `chaikin`, pursuit | −7.7 % [−8.3, −7.1] | −10.2 % [−11.0, −9.4] | −1.3 % | −14.8 % [−27.2, −3.0] | +4.9 % [+3.6, +6.1] | 35 | — |
| `fillet`, pursuit | −7.6 % [−8.2, −7.0] | −9.8 % [−10.6, −9.0] | −1.2 % | −5.9 % [−18.8, +6.5] | +4.9 % [+3.5, +6.1] | 0 | — |

With Demo's visible route target, the smoothed routes turn barely less, since `route_target()` already skips every waypoint in sight, and the splines bring more contact into Bottleneck and Chaos: their agents cut the samples towards the corners of the gap. Pure pursuit follows the curve and removes most of it: Bottleneck turns 33 % less with 36 % fewer contact episodes. `shortcut` changes nothing, since `Navigation::path()` already pulls its route taut by line of sight.

## Flow fields (2026-12-05)

Measured on 2026-12-05 (Linux, GCC, Release, 30 seeds of 60 s), routes against fields:

| | Rally | Bottleneck |
| --- | --- | --- |
| Tier 1 | 0 against 0 | 0 against 0 |
| Contact episodes | 8.53 → 0.03, −99.6 % | 8.07 → 0, −100 % |
| Legs per minute | 203 → 174, −14.9 % [−19.1, −10.7] (reported) | 68.0 → 78.8, +16.0 % [+12.2, +19.6] (gate, *not worse*) |
| Routes planned per minute | 998 → 329, −67 % (gate, *better*) | 409 → 184, −55 % (gate, *better*) |
| Fields built per run | 30 | 21 |
| Wall time per tick, `--jobs 1`, median | 123 → 133 µs, +8 % | 29.5 → 33.3 µs, +13 % |

Before settling Rally's gates, the user had one more attempt measured: the field ending at the group's edge, and kept, not built again, while its crowd arrives. Each source and radius was measured:


| Variant | Rally's legs per minute |
| --- | --- |
| All goals, radius 4 (Demo's choice) | −14.4 % |
| Anchor alone, radius 4 | −20 % |

None held within 5 %.

## Formation slots (2026-12-05)

Measured on 2026-12-05 (Linux, GCC, Release, 30 seeds of 60 s), `fixed` against `assigned`:

| | Fleet | Swarm | Pooled |
| --- | --- | --- | --- |
| Tier 1 | 0 against 0 | 0 against 0 | not worse (gate) |
| Contact episodes | 0 → 0 | 8.4 → 2.77 | −67.1 % [−80.6, −54.4] (gate, *not worse*) |
| `slot_error` | 0.382 → 0.300, −21.6 % | 1.096 → 0.448, −59.1 % | −49.4 % [−52.0, −46.9] (gate, *better* beyond 10 %) |
| `formation_error` | 1.300 → 1.458, +12 % | 1.945 → 1.743, −10 % | −1.4 % [−2.7, −0.1] (reported) |
| Legs per minute | 2021 → 12 | 3178 → 30 | reported: only the first legs, to the slots of the start |
| Ticks per wall-clock second | −8 % | −3 % | reported |

## The comparison (2026-12-03 and 2026-12-04)

Measured on 2026-12-03 (Linux, GCC, Release): the standard experiment against itself, two outputs by `compare`, is *equivalent* on every tier, every interval [0, 0]; `avoidance.json` finds legacy steering *worse* on tier 2, contact 0.024 against 1.083 pair-seconds per run, +4508 % [+4024, +5021], after tier 1 equivalent; with tier 2 in episodes (2026-12-04) it is still *worse* there, 2.30 against 10.15 episodes per run, +341 % [+309, +373], and the tiers after it are unchanged (no deep overlap and no exhausted sweep in either); tier 3 is also worse (−37.0 % [−37.6, −36.4] legs per minute over the nine scenarios with legs; −60.3 % [−62.3, −58.4] when it was pooled by difference) and tier 4 better (−27.4 % [−33.7, −21.0] waiting), and the formation error is 0.32 against 0.76 units, +140 %.

**Contacts by pair** on the standard experiment, 2026-12-04: 2.16 episodes per run, 1.88 between two agents (Swarm 8.4, Bottleneck 8.07, Chaos 1.43, Maze 0.9 per run, none in the other showcases), 0.28 of props (all in Terrain, 2.8 per run, agents with the passive props) and none of the player, which the runs do not steer.

## The guarantee (2026-12-04 and 2026-12-05)

Measured on 2026-12-04 with Kinetra `a16bc19` (Linux, GCC, Release, 30 seeds of 60 s per scenario, each switch against the standard experiment):

| Switch | Result |
| --- | --- |
| `exactPredicates` | Every one of the 300 runs equal to the standard run bit for bit (the same fingerprint): no sign that Demo's avoidance decides lies within rounding of zero, so contact with props is unchanged, 0.28 episodes per run; *equivalent* on every tier |
| `rotationalSweep` | Tier 2 *better*, 2.16 against 1.90 episodes per run, −12.0 % [−14.2, −10.0]: episodes with props 0.28 against 0.017 (−94 %, all in Terrain), agent pairs unchanged (1.88), one episode of the player in one Terrain run; tiers 1, 3 and 4 *equivalent* |
| `guaranteedAvoidance` | **Fails the acceptance.** Agent-pair episodes 1.88 against 0.28 per run, −85 %, but not zero: every one in Swarm (all 30 runs), and every one of those in its first two ticks. Tier 2 *better*, −73.9 % [−81.2, −67.0]; tier 1 zero on both sides. Legs per minute *worse*, −29.7 % [−30.5, −28.9] (Swarm 3178 against 1169, Maze 22.5 against 8.4, Circle 96 against 65, Fleet 2021 against 1818), waiting +422 %, and the simulation half as fast (−45 % ticks per second) |

Why the guarantee falls short, found with a trace of each tick's `kinetra::AvoidanceResult::unguarded` and the touching pairs (Swarm, seed 22):

- **Swarm starts outside the guarantee.** Its sunflower slots begin 0.6 units apart for agents of radius 0.45, so the authored agents overlap before the first tick, and the pairs still touch after ticks 1 and 2 while avoidance parts them. A start that overlaps is outside the guarantee by its contract; only a Swarm whose slots lie at least two radii and the clearance apart can pass, which changes the scenario and its recording.
- **Walls changed velocities.** Before every agent avoided terrain, an agent on a route bounced off Swarm's pillar (its velocity fell by 1 unit per second in one tick), its pair became unguarded and touched 14 ticks later; the same in Maze, Bottleneck and Chaos. With terrain in every agent's avoidance those episodes are gone, at a cost: Maze 22.1 against 8.4 legs per minute, Doorway 42 against 36.
- **Braking regions cost throughput** (D2). The hard constraint keeps the pair's swept braking regions apart, each its envelope swept over its stopping distance (0.67 units at 4 units per second), as if the leader stood still: a follower at the same velocity needs 2 × 0.45 + 0.67 + 0.03 + 0.05 ≈ 1.65 units, its stopping distance and its travel over the tick included, where Swarm's slots lie about 1.06 apart, so the formation stretches and Swarm loses 61 % of its legs, Circle 31 %.
- **The world's step is not `position + velocity × dt`.** `World::step`'s two substeps move a body by `v·dt + ¾·a·dt²`, the guarantee assumes `v·dt + a·dt²`: a braking agent overshoots by about 0.0002 units per tick, enough to leave a pair whose constraint binds just outside the guarantee (unguarded) in some ticks, though no contact followed in the runs.

**With Kinetra `d0a82da`** ([Kinetra#200](https://github.com/SMB-M87/Kinetra/pull/200)), which answers the last three: cooperative pairs keep their simultaneous braking trajectories apart, so a follower keeps about two radii, the clearance and twice its travel over the tick; terrain beside a route is `hard_only`; and the guarantee computes with `StepDisplacement::world_step`. Remeasured on 2026-12-04 (`guarantee.json`, Linux, GCC, Release), still **failing** both gates, by much less:

| Scenario | Agent-pair episodes per run, off / on | Legs per minute, off / on |
| --- | --- | --- |
| Maze | 0.9 / 0 | 22.5 / 21.9 |
| Doorway | 0 / 0 | 42 / 36 |
| Corridor, Crossing, Circle | 0 / 0 | 48, 66, 96 / the same |
| Bottleneck | 8.07 / 0 | 68 / 56.6 |
| Chaos | 1.43 / 0 | 433.8 / 407.9 |
| Fleet | 0 / 0 | 2021 / 1960 |
| Swarm | 8.4 / 2.77 | 3178 / 2717 |
| Terrain | 0 / 0 | none |

- Agent pairs: 1.88 against 0.28 episodes per run; every one is in Swarm and falls in its first six ticks (each seed counts as many in 0.05 s as in 60 s), from its authored overlapping start. Every other scenario has none in any run.
- Tier 2 *better*, −73.8 % [−81.0, −66.8]; tier 1 zero on both sides.
- Legs per minute −6.7 % [−7.3, −6.0], against −29.7 % before; waiting +844 %, most of it in Bottleneck (1.3 against 44.8 agent-seconds) and Chaos (3.2 against 31.2), where agents now wait their turn instead of touching.

**The mutation check**, measured on 2026-12-05 (Kinetra `da55585`, Linux, GCC, Release), agent-pair contact episodes per run:

| Variant | Maze | Bottleneck | Every other scenario | Gate |
| --- | --- | --- | --- | --- |
| Reciprocal avoidance, the `baseline` | 0.9 | 8.07 | Chaos 1.43, the rest 0 | |
| With the guarantee | 0 | 0 | 0 | passes, 0 in all 270 runs |
| `drop_hard_constraint` | 0.033 (1 run) | 0.13 (4 runs) | 0 | fails |
| `minimax_relaxation` | 0 | 1.47 (29 runs) | 0 | fails |

The run exits 1. The dropped constraint touches seldom, as the other hard constraints and the ORCA planes still hold most pairs apart, but the gate asks zero in every run.

## Tuning (2026-12-05)

Measured on 2026-12-05 (Linux, GCC, Release, 4 jobs). The search: 20 generations of 8 candidates, 160 evaluations of 300 runs of 60 s, 88 minutes with the validation. The median score of a generation fell from 3.33 to 1.40 and the spread of the horizon from 0.59 to 0.05 s, toward its lower bound; the score counts episodes, so Maze, under one per run, moves it in steps (2.22 is a worst seed of two). Its best, generation 17 candidate 2, has the score 0.714 against the baseline's 5.56:

| Value | Today | `tuned` |
| --- | --- | --- |
| `responseTime` (s) | 0.25 | 0.696 |
| `horizon` (s) | 1.5 | 0.517 |
| `clearance` (units) | 0.05 | 0.194 |
| `passingBias` | 0.05 | 0.059 |

On the held-out seeds, [motion-tuning.json](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/experiments/motion-tuning.json) passes every gate, and the worst seed in contact episodes is better in every showcase with contact (Maze 3 → 1, Bottleneck 14 → 5, Chaos 5 → 2, Swarm 12 → 6, Rally 12 → 7) and not worse in the others:

| | Today → `tuned` per run | Pooled |
| --- | --- | --- |
| Tier 1 | 0 → 0 in all 330 runs | at most 0 (gate) |
| Contact episodes | Maze 1.6 → 0.03, Bottleneck 8.8 → 2.0, Chaos 1.83 → 0.27, Swarm 8.87 → 3.27, Rally 7.83 → 4.27, Terrain 3.7 → 3.67, the others 0 | −58.6 % [−63.3, −53.8] (gate, *better* beyond 5 %) |
| Legs per minute | Bottleneck +12.6 %, Rally +12.0 %, Chaos +8.2 %, Swarm +3.7 %, Maze +1.9 %, Doorway and Crossing equal, Corridor −0.2 %, Fleet −9.4 %, Circle −16.7 % | +0.8 % [−0.1, +1.6] (gate, *not worse*) |
| Waiting | | −24.2 % [−49.4, +4.1] (reported) |

The legs gate pools, each scenario weighing the same, so it lets Circle (96 → 80, in every seed) and Fleet (2021 → 1831) pay for the gains elsewhere. One value at a time (seeds 101 and 102): Circle's loss is the shorter horizon's alone (80 with it, 96 with each of the others), Fleet's mostly the larger clearance's (1938 against 2020) and the rest the values together; Fleet's legs are a race with the next command a quarter second away ([convergence](https://github.com/SMB-M87/Kinetra-Lab/blob/ac5778a1fa40f36620ac2b5266030adeec47c358/labs/demo/tests/README.md#convergence)). Whether step 14 adopts the values with these two losses is its decision, with this table.

**Why every showcase trains.** The first tuning trained on the six scenarios with contact alone, since `tune` then refused a scenario whose baseline mean is zero. It found response time 0.555 s, horizon 0.778 s, clearance 0.132 and passing bias 0.008: on its held-out seeds contact −52.9 % [−57.9, −48.0] and legs per minute +10.1 %, but over every scenario Circle fell from 96 to 31.7 legs per minute and Crossing from 66 to 60, which it never saw. So `tune` now keeps such a scenario for the constraints.
