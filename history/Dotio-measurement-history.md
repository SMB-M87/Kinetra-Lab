# Dotio measurement history

*Moved from [`docs/wiki/Dotio-measurement-history.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/323841cca0a6c41930863f4c01847915b508992a/docs/wiki/Dotio-measurement-history.md) at commit 323841c.*

The dated measurements of Dotio's experiments, each with what it showed at the time. These are logs: what each experiment checks, how to run it and its latest result are in [Dotio's test guide](https://github.com/SMB-M87/Kinetra-Lab/blob/323841cca0a6c41930863f4c01847915b508992a/labs/dotio/tests/README.md#experiments). Moved out of Dotio's guide by [#842](https://github.com/SMB-M87/Kinetra-Lab/issues/842).

## Paths: every method (2026-12-04)

Every method, measured on 2026-12-04 with [paths-methods.json](https://github.com/SMB-M87/Kinetra-Lab/blob/323841cca0a6c41930863f4c01847915b508992a/labs/dotio/experiments/paths-methods.json) (Linux, GCC, Release, 30 seeds of 180 s at every difficulty, 1,170 runs, 167 s), against today's routes, pooled over the difficulties; no run of any method had an enemy-tick in a wall:

| Method | Turning on routes | Peak curvature on routes | Path length | Pursuit success | Pursuit duration | Fallbacks per run |
| --- | --- | --- | --- | --- | --- | --- |
| `shortcut` | +8.2 % [+3.0, +13.5] | +32.7 % [+23.8, +42.3] | −0.2 % [−1.7, +1.3] | −0.9 % [−3.8, +1.7] | +0.8 % [−5.4, +7.4] | 0 |
| `funnel` | +13.1 % [+9.2, +17.4] | +15.2 % [+10.6, +20.2] | −0.1 % [−1.8, +1.6] | −1.4 % [−4.0, +1.0] | +1.3 % [−4.0, +7.0] | 1847 |
| `catmull_rom` | −12.7 % [−16.2, −9.2] | −23.6 % [−26.8, −20.4] | +0.4 % [−1.1, +2.0] | −0.2 % [−3.0, +2.6] | −1.9 % [−7.6, +3.9] | 150 |
| `funnel_catmull_rom` | +6.0 % [+2.1, +10.1] | −10.2 % [−13.5, −6.7] | +0.8 % [−0.8, +2.5] | −1.2 % [−4.1, +1.8] | −1.1 % [−7.9, +5.6] | 1804 |
| `chaikin` | −19.9 % [−23.4, −16.3] | −28.2 % [−31.1, −25.1] | −1.2 % [−2.5, +0.2] | −1.4 % [−4.0, +1.4] | +0.8 % [−5.2, +6.6] | 120 |
| `fillet` | +3.8 % [+0.0, +7.7] | +17.4 % [+9.7, +25.4] | −1.4 % [−2.7, −0.1] | +0.1 % [−2.2, +2.7] | −2.2 % [−8.3, +3.9] | 23 |
| `none`, pursuit | +23.4 % [+19.2, +27.9] | +1.4 % [−2.7, +5.6] | −0.2 % [−1.5, +1.2] | −0.6 % [−2.9, +1.6] | +0.4 % [−5.1, +6.0] | 0 |
| `shortcut`, pursuit | +3.6 % [+0.0, +7.7] | +0.6 % [−5.7, +7.9] | −0.6 % [−2.1, +0.9] | −2.1 % [−4.3, +0.1] | +5.8 % [−0.4, +11.7] | 0 |
| `funnel`, pursuit | +19.2 % [+14.7, +23.9] | +4.1 % [−0.7, +9.0] | −0.6 % [−2.1, +0.8] | −0.3 % [−2.8, +2.3] | −0.7 % [−7.3, +5.8] | 1794 |
| `catmull_rom`, pursuit | −21.7 % [−24.8, −18.2] | −42.3 % [−44.5, −39.8] | +0.3 % [−1.2, +1.7] | −1.0 % [−3.5, +1.4] | +0.9 % [−5.8, +7.5] | 156 |
| `funnel_catmull_rom`, pursuit | −4.0 % [−6.8, −0.8] | −33.6 % [−35.9, −31.0] | −0.1 % [−1.6, +1.4] | −0.5 % [−3.2, +1.9] | −1.5 % [−7.3, +4.4] | 1795 |
| `chaikin`, pursuit | −25.3 % [−28.1, −22.2] | −48.1 % [−50.0, −46.1] | −1.9 % [−3.4, −0.4] | −0.3 % [−2.9, +2.3] | −0.0 % [−5.7, +6.2] | 118 |
| **`fillet`, pursuit** | −31.4 % [−33.6, −28.9] | −45.8 % [−47.3, −44.1] | −1.4 % [−2.8, +0.0] | −0.1 % [−2.8, +2.6] | −3.1 % [−9.7, +3.2] | 23 |

Dotio's routes are cell by cell, so every method that keeps a corner sharp turns more than today's `PassWithin`, which cuts each corner 0.666 cells early: `shortcut`, `funnel` and pursuit alone. The funnel's taut path runs a quarter cell from a wall's corner, inside the enemy's footprint, so about 1,800 of its spans per run fall back. Rounded corners with pursuit turn least: `fillet` −31 % and `chaikin` −25 % on turning, both −46 to −48 % on peak curvature, with paths 1 to 2 % shorter. Per difficulty, today's routes → `fillet` with pursuit:

| Difficulty | Turning (rad per cell) | Peak curvature (rad per cell) | Path length per pursuit | Pursuit success | Pursuit (s) |
| --- | --- | --- | --- | --- | --- |
| Easy | 0.338 → 0.209 | 2.066 → 1.108 | 1.126 → 1.112 | 70.9 % → 69.5 % | 4.00 → 3.89 |
| Medium | 0.383 → 0.276 | 2.259 → 1.244 | 1.183 → 1.160 | 91.5 % → 92.2 % | 2.96 → 2.88 |
| Hard | 0.418 → 0.304 | 2.483 → 1.332 | 1.160 → 1.151 | 98.6 % → 98.9 % | 2.06 → 1.97 |

## Game search baseline (2026-12-05)

The baseline, measured on 2026-12-05 (Linux, GCC, Release, four threads; 22, 47 and 157 s), today's AI; in seeds 1 to 30 the mixed player draws 15 walkers, 7 evaders and 8 kiters:

| Scenario | Pursuit success | Pursuit (s) | Spread of a paired difference, success / duration | Player deaths per 10 min | Slowest decision (ms) |
| --- | --- | --- | --- | --- | --- |
| `easy` | 71.3 % | 3.99 | ±7.6 % / ±8.1 % | 0.0 | 0.35 |
| `medium` | 91.6 % | 2.95 | ±3.0 % / ±8.2 % | 14.8 | 0.26 |
| `hard` | 98.6 % | 2.05 | ±0.7 % / ±7.6 % | 33.4 | 0.20 |
| `easy:mixed` | 88.5 % | 2.26 | ±9.9 % / ±22.0 % | 5.1 | 0.31 |
| `medium:mixed` | 97.0 % | 1.80 | ±2.9 % / ±21.8 % | 19.8 | 1.10 |
| `hard:mixed` | 99.5 % | 1.45 | ±0.6 % / ±17.2 % | 37.3 | 0.34 |

| Scenario | Value (rounds per start) | Gap (rounds per start) | Uncaptured |
| --- | --- | --- | --- |
| `capture-1` | 9.45 | 3.50 | 6.5 % |
| `capture-2` | 11.07 | 3.67 | 3.0 % |

Pursuit success and duration are the pooled sums of the statistics; the gates compare the mean of the runs' own shares, such as 0.709 on `easy`. The spread is the half-width of a 95 % interval of the relative paired difference of a scenario's mean, were the candidate's runs independent of the baseline's: 1.96 · √2 · SD / √30 over the mean, an upper bound, since pairing by seed narrows it as far as the two runs stay alike. Today's walker resolves D12's band of 10 % on its own; the mixed player does not, as its strategies differ by seed (the evader breaks sight often and is found within a second: 7.8 pursuits per enemy-minute of 0.91 s on Hard, against the walker's 3.6 of 2.05 s; the kiter keeps its enemy in sight, 1.8 of 1.22 s), so its pursuit duration varies by ±17 to ±22 % per scenario, pooled with the walker's to about ±9 % on Hard and ±8 % over the band's four scenarios. A gain of 10 % in pursuit duration on Hard therefore passes *better* only when the paired interval is narrower than this bound or the gain is near 20 %. Ticks per second on Hard are about 16,500 for both players. The slowest decision is a wall time, the largest of 30 runs, and varied between two runs of the same games from 0.2 to 1.4 ms on a shared machine; D12's 2 ms at level 2 has that margin.

## The pursuit search against the baseline (2026-12-05)

Level 2 of the [pursuit search](https://github.com/SMB-M87/Kinetra-Lab/blob/323841cca0a6c41930863f4c01847915b508992a/labs/dotio/README.md#pursuit-search) against today's AI, measured on 2026-12-05 (Linux, GCC, Release, four threads), the experiments as bundled:

| Experiment | Gate | Change | 95 % interval | Verdict |
| --- | --- | --- | --- | --- |
| `game-hard.json` | `pursuit_s`, not worse within 10 % | −2.9 % | [−7.8 %, +2.1 %] | not worse |
| | `pursuit_success`, not worse within 1 % | +0.1 % | [−0.3 %, +0.5 %] | not worse |
| | `overlap_ticks`, within one per run | 0 | [0, 0] | not worse |
| | `stuck`, within one per run or 10 % | +40 % (0.17 to 0.23 per run) | [−40 %, +130 %] | not worse |
| `game-band.json` | `pursuit_success`, equivalent within 10 % | +1.7 % | [+0.1 %, +3.4 %] | equivalent |
| | `pursuit_s`, equivalent within 10 % | −7.6 % | [−11.4 %, −3.7 %] | inconclusive, shorter |
| | `overlap_ticks` | 0 | [0, 0] | not worse |
| | `stuck`, within one per run or 10 % | −27.8 % (0.15 to 0.11 per run) | [−88.9 %, +33.3 %] | not worse |
| `capture.json` | `capture_gap`, better beyond 25 % | −48.9 % | [−75.7 %, −26.4 %] | better |
| | `uncaptured`, not worse | −57.9 % | [−94.7 %, −26.3 %] | not worse |

Per scenario, pursuit duration on `hard` −4.0 % [−10.1, +2.1] and on `hard:mixed` −1.6 % [−9.5, +6.9]; the capture gap in rounds per start 2.24 against 3.50 with one pursuer and 1.42 against 3.67 with two, the uncaptured starts 4.0 % against 6.5 % and none against 3.0 %. The paired spread of pursuit duration, same seed and strength alone differing, is ±6 to ±8 % per scenario on Hard, the walker's too, so pairing narrows it little: *better beyond 10 %* would need a gain near 18 %. The stuck episodes are a few per experiment, and their intervals are hundreds of per cent wide at a floor of zero; their gates therefore allow one episode per run. Settled with the user on 2026-12-05 in #248: pursuit duration on Hard is gated *not worse* here and reported, its gain of 10 % moves to step 11's tuning of the weights and is required at the defaults in step 14; the band's pursuit duration on Easy and Medium, shorter than D10's band allows, is step 11's presets' to bring back. The verdicts above under these gates follow from the same measurement's intervals. Speed: about 56 to 65 % of level 0's updates per second on Hard (125 against 70 µs per update over 180 s), and the slowest decision up to 20 ms, against 1 to 15 ms at level 0 on the same shared machine; both are reported, and `kinetra_dotio_strength_speed` holds the floor of 50 %.

## Levels 3 and 4 (2026-12-05)

Measured on 2026-12-05 (Linux, GCC, Release, four threads), against level 2:

| Experiment | Candidate | Gate | Change | Interval | Verdict |
| --- | --- | --- | --- | --- | --- |
| `strength-hard.json` (seeds 1–30) | `level-3` | `pursuit_s`, reported (10 % bound) | +6.9 % | [+0.8 %, +13.2 %] | worse |
| | `level-4` | | +6.0 % | [+0.4 %, +12.1 %] | worse |
| | `level-3-alpha-beta` | | +4.1 % | [−1.0 %, +9.5 %] | not worse |
| | `level-4-alpha-beta` | | +7.0 % | [+0.5 %, +14.1 %] | worse |
| | all four | `pursuit_success`, `overlap_ticks`, `stuck` (gates) | | | not worse |
| The same, seeds 1–120 | `level-3` | `pursuit_s`, reported | +2.9 % | [−0.7 %, +6.5 %] | not worse |
| | `level-4` | | +2.0 % | [−1.6 %, +5.6 %] | not worse |
| | `level-3-alpha-beta` | | +2.6 % | [−1.2 %, +6.5 %] | not worse |
| | `level-4-alpha-beta` | | +3.4 % | [−0.3 %, +7.4 %] | not worse |
| `strength-capture.json` | `level-3` | `capture_gap`, not worse within 10 % | −11.2 % | [−23.2 %, −1.8 %] | not worse |
| | `level-4` | | −8.9 % | [−19.6 %, +0.8 %] | not worse |
| `search-methods.json` | `monte-carlo` | `capture_gap`, better | −3.8 % | [−6.9 %, −1.4 %] | better |

- **In play** pursuit success, wall overlaps and stuck episodes pass at both levels; the pursuit duration does not gain from a larger group. Over 120 seeds every candidate lies within +2 to +3.4 % of level 2; on the experiment's 30 seeds the paired spread, ±6 %, puts the same small loss past the 10 % bound for three of the four. Settled with the user on 2026-12-05 in #248: `strength-hard.json` reports the pursuit duration and gates the rest; step 11's tuning of the weights must bring the levels 3 and 4 to *not worse* than level 2 within 10 % on the seeds 1 to 30.
- **In the capture game** the gap in rounds per start is 1.25 and 1.69 against 2.24 with one pursuer, 1.29 and 1.21 against 1.42 with two (both by alpha-beta at the larger budget) and 8.53 and 8.47 against 8.81 with three; the uncaptured starts fall from 1.5 % to 0.5 % and 0.8 %.
- **The methods.** With three pursuers at equal budgets, tree search captures 3.8 % sooner than alpha-beta over 500 seeds no setting was chosen on (8.59 against 8.93 rounds), and 3.6 % at level 4's budget; over the seeds 1 to 200 both are within 1 %. So the threshold stays at three. In play the two are alike (above). Tree search's settings were measured on the seeds 201 to 500: exploration 0.05 to 0.25 capture alike; the design's two greedy playout rounds captured later than none (at 0.25, 9.6 against 8.1 rounds over 100 seeds), since a greedy playout sends every pursuer down the same route; rewards scaled to the root's evaluation alone captured later than to twice it.
- **Speed** (`kinetra_dotio_strength_speed`, alone): level 2 keeps 75 %, level 3 63 to 72 % and level 4 57 to 64 % of level 0's updates per second on Hard. Level 4's budget of 3,000 is the one that keeps a margin: at 4,000 it kept 51 to 52 %. Per update over the experiment's games, 59 and 65 µs at the levels 3 and 4 against 54 at level 2 and 44 at level 0 (four threads); the slowest decision is 2 to 8 ms against 3 to 6 ms at level 2, a wall time on a shared machine. Kinetra's distance table (`pursuit_table_vertices`) made this possible: before it, level 2 alone kept 54 %.
