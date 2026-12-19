# i4sim measurement history

*Moved from [`docs/wiki/i4sim-measurement-history.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/43c6654d61ce7e763900d351d7e44498f83e074f/docs/wiki/i4sim-measurement-history.md) at commit 43c6654.*

The dated measurements of i4sim's experiments, each with what it showed at the time. These are logs: what each experiment checks, how to run it and its latest result are in [i4sim's test guide](https://github.com/SMB-M87/Kinetra-Lab/blob/43c6654d61ce7e763900d351d7e44498f83e074f/labs/i4sim/tests/README.md#experiments). Moved out of i4sim's guides by [#842](https://github.com/SMB-M87/Kinetra-Lab/issues/842).

## Convergence checks before #244's last step

Before that step, rerun with tier 1 *not worse* on 2026-12-04, on `main`'s defaults, both files gave the verdicts of the table below on every gate: Reciprocal's 400 and 800 cut nothing on either side and pass tier 1, its 200 is *worse* there (1.06 mover-seconds per run [1.01, 1.12] against a bound of 0.05); Improved's bound is 10 % of 2.67, 0.27 mover-seconds per run, which 200 exceeds wholly (+5.25 [+1.76, +10.10]: *worse*) and 400 and 800 straddle (+0.15 [−1.49, +1.59] and +1.19 [−0.78, +3.72]: *inconclusive*). Wall times 1,560 and 934 s.

Measured on 2026-12-03 on `main` (Lab `b84fa27` with this change, Kinetra `5abbcf6`), each step against 1600 steps per second, pooled over the floors; the cuts in ticks, then tier 1, reported beside the gates. Both checks fail at the default step, so both files exit 1:

| Profile, step | Tier 1, cuts in mover-seconds (gate) | Tier 2, products per hour (gate) | Tier 3, waiting (gate) | Cuts in ticks, tier 1 until 2026-12-04 (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| Reciprocal, 200 | 1.06 against 0 per run [+1.01, +1.12], worse | +0.5 % [-0.1, +1.1], inconclusive | -49.1 % [-68.3, -32.7], better | 212 against 0, worse | **worse** |
| Reciprocal, 400 | 0 against 0, equivalent | +0.1 % [-0.6, +0.8], equivalent | +7.6 % [-14.8, +29.1], inconclusive | 0, equivalent | inconclusive |
| Reciprocal, 800 | 0 against 0, equivalent | -0.1 % [-0.8, +0.6], equivalent | -0.3 % [-19.4, +17.3], equivalent | 0, equivalent | **equivalent** |
| Improved, 200 | +196.7 % [+65.7, +378.0], worse | -0.6 % [-1.1, -0.2], worse | +360.1 % [+150.2, +732.4], worse | -62.9 % [-117.2, -19.7], *better* | **worse** |
| Improved, 400 | +5.5 % [-55.9, +59.7], inconclusive | -0.3 % [-0.6, 0.0], equivalent | -40.3 % [-83.4, -7.4], inconclusive | -73.6 % [-122.2, -41.2], *better* | inconclusive |
| Improved, 800 | +44.6 % [-29.3, +139.4], inconclusive | -0.1 % [-0.3, +0.2], equivalent | -31.8 % [-69.9, +1.6], inconclusive | -27.7 % [-76.7, +22.4] | inconclusive |

What it shows: Reciprocal at the default step cuts above the negligible length 1.06 mover-seconds per run where no finer step cuts at all, and waits half as long, the finding of 2026-11-30 decided now by the gates; 400 is still open on waiting and 800 converges. Improved at the default step is decided *worse* on every gate, waiting 4.6 times as long, and its cuts last three times as long in simulated time while their count in ticks is *better*: a cut that lasts as long counts eight times as many ticks at 1600 as at 200, so tier 1 in ticks reverses the verdict between steps. Without a margin, tier 1 in seconds is *equivalent* only when both sides never cut, as Reciprocal's finer steps; Improved, which cuts at every step (2.7 mover-seconds per run at 1600), stays *inconclusive* there however well it converges. The runs took 1,633 s (Reciprocal) and 908 s (Improved) on four threads; the budgets are 1,800 and 1,200 s.

The two paragraphs below were measured with #244's switches before its last step turned them on and removed them.

**With the exact relaxation** (`exactRelaxation`, #244 step 7), every variant of both files switched on, on 2026-12-04 at Lab `636b5c7` with Kinetra's step 6 (SMB-M87/Kinetra#183): Reciprocal at 200 cuts 0.076 mover-seconds per run where 1600 cuts none (on `main` 1.06: 93 % of the gap closed), waits −23.6 % [−62.4, +0.8] against 1600 (on `main` −49.1 %: 60 % of the gap on the log scale), throughput −0.3 % [−1.2, +0.9]; still *worse* on tier 1, which without a margin fails on any cut. 400 is *inconclusive* (waiting −8.0 % [−44.9, +16.3]), 800 *inconclusive* on waiting alone. Improved is not helped: at 200 throughput −2.1 % [−5.1, −0.7] and waiting +298 % [+239, +361], both *worse*, as on `main`; its cuts are *inconclusive* at every step. Both files still exit 1. Wall times 1,587 s and 957 s.

**With the pair time of impact** (`pairTimeOfImpact`, #244 step 8), alone and with the exact relaxation (S1+S3), every variant of both files switched on, on 2026-12-04 with Kinetra `4858d9b` (SMB-M87/Kinetra#184). Each step against 1600 with the same switches:

| Profile, switches, step | Cuts, mover-s per run (gate) | Products per hour (gate) | Waiting (gate) | Verdict |
| --- | --- | --- | --- | --- |
| Reciprocal, S3, 200 | 0.003 against 0 [0.001, 0.005], worse | +0.6 % [−0.3, +1.4], inconclusive | −48.1 % [−69.0, −29.7], better | **worse** |
| Reciprocal, S3, 400 / 800 | 0 against 0 | −0.1 % / +0.4 % | +9.7 % [−13.5, +33.3] / −1.0 % [−21.5, +22.3] | inconclusive |
| Reciprocal, S1+S3, 200 | 0.007 against 0 [0.005, 0.010], worse | 0.0 % [−0.7, +0.7], equivalent | −2.6 % [−17.5, +12.1], equivalent | **worse** (tier 1 alone) |
| Reciprocal, S1+S3, 400 | [0, 0], inconclusive | −0.7 % [−1.6, +0.1], inconclusive | +43.5 % [+16.7, +74.8], worse | **worse** |
| Reciprocal, S1+S3, 800 | 0 against 0 | −1.2 % [−3.0, +0.1], inconclusive | +49.3 % [+16.0, +98.7], worse | **worse** |
| Improved, S3, 200 | −6.6 % [−197.8, +91.6], inconclusive | −0.7 % [−1.2, −0.3], worse | +217 % [+87, +407], worse | **worse** |
| Improved, S3, 400 / 800 | inconclusive | −1.0 % [−2.4, −0.2], worse / +0.1 % | +183 % [−81, +657] / −46.8 % [−112.8, −1.5] | worse / inconclusive |
| Improved, S1+S3, 200 | −59.7 % [−180.8, +8.5], inconclusive | −2.0 % [−5.0, −0.7], worse | +150 % [+85, +201], worse | **worse** |
| Improved, S1+S3, 400 / 800 | inconclusive / −79.4 %, better | +0.3 % / 0.0 % | −37.4 % / −49.7 %, inconclusive | inconclusive / better |

The pair time of impact closes Reciprocal's cut gap at the default step (1.06 mover-seconds per run on `main`, 0.003 with S3: 99.7 %), and with the exact relaxation the waiting gap too (−2.6 %, equivalent, against −49.1 % on `main`); only tier 1, which without a margin fails on any cut, still decides 200 *worse*. With both switches Reciprocal waits less at 1600 (99.7 per goal-hour, against 123.1 with S3 alone), so 400 and 800 are decided *worse* on waiting (143.1 and 148.9); the cause was the exact relaxation of Reciprocal's seek, which pulls the preferred velocity 21 % and 12 % more weakly per second at 400 and 800 than 1 / response time (below). Improved is not helped: its waiting gap at the default step is the avoidance's chatter in Kinetra's `steer()` (below). No run has a contact or an invariant violation. Wall times 1,333, 1,355, 809 and 819 s on four threads.

**With Reciprocal's seek linear under the exact relaxation**, on 2026-12-04 with Kinetra `29b3359`: its overlap escape still relaxes exactly. Tier 1 below in mover-seconds per run, against the user's rule of 2026-12-04, *not worse*: the interval's upper end within max(0.05 mover-seconds per run, 10 % of the baseline).

| Reciprocal, switches, step | Cuts, mover-s per run | Not worse (tier 1) | Products per hour (1 %) | Waiting (20 %) |
| --- | --- | --- | --- | --- |
| S1, 200 | 0.135 against 0 [0.126, 0.145] | no | −0.3 % [−0.9, +0.3], equivalent | −23.2 % [−42.2, −6.8] |
| S1, 400 / 800 | 0 / 0 | yes | −0.4 % / +0.1 % | +1.3 % [−17.3, +20.0] / −1.4 % [−19.7, +18.2], equivalent |
| S1+S3, 200 | 0.007 against 0 [0.005, 0.010] | yes | −0.1 % [−0.6, +0.3], equivalent | −14.4 % [−31.9, +2.8] |
| S1+S3, 400 | 0 | yes | −0.5 % [−1.1, +0.1] | +9.4 % [−7.6, +27.8] |
| S1+S3, 800 | 0 | yes | −0.2 % [−0.8, +0.4], equivalent | +8.5 % [−5.8, +23.7] |

The waiting at 400 and 800 that S1+S3 decided *worse* with exact seek (+43.5 % and +49.3 %) is gone. At 200 the waiting gap is −14.4 % against −2.6 % with exact seek, *inconclusive* on 30 seeds. Wall times 1,465 and 1,663 s.

**Why Improved waits longer at the default step.** Every waiting window (0.1 s, net displacement at most 1 mm, more than 10 mm from the goal) of Improved on `main`, five floors, seeds 1–10, 600 s after 60 s, classified by what the mover's steering did in it: at 200 steps per second 1,364 mover-seconds, of which 827 in windows where the avoidance of `steer()` switched on and off four times or more; at 1600, 603 mover-seconds, 46 of them so. The chatter accounts for more than the whole gap (781 against 761 mover-seconds). The avoidance switches on when a ray along the mover's velocity meets a neighbor's box widened by the 2 mm clearance, and then turns the mover toward an escape velocity at top speed (400 mm/s); the acceleration limit, 24,000 mm/s², changes the velocity by 120 mm/s in a default step, more than the 30 to 60 mm/s of a slow approach beside a neighbor, so the velocity overshoots the ray's edge, the avoidance switches off, seek turns the mover back, and the cycle repeats every two to three steps with no net progress. At 1600 steps per second the change is 15 mm/s a step and the mover slides along the edge. Neither the exact relaxation (the limit binds, not the time constant) nor the pair time of impact touches it: on `4320x2400`, seeds 1–3, the chatter is 194 of 237 mover-seconds of waiting on `main`, 158 of 216 with S1, 81 of 128 with S3 and 118 of 161 with both.

## Improved's convergence (#244)

Improved's convergence (#244): its plain escape switched on and off at the edge of its look ahead and, at 200 steps per second, chattered there in place; it waited about four times as long as at 1600. Improved now avoids with Kinetra's bounded escape (`kinetra::SteerAvoidance::bounded_escape`), with the floor's borders as its walls ([tests](https://github.com/SMB-M87/Kinetra-Lab/blob/43c6654d61ce7e763900d351d7e44498f83e074f/labs/i4sim/tests/README.md#convergence-checks)). Measured before the switches were removed: at the default step it cut tier 1 by 98 % against the plain escape and kept throughput and waiting; against 1600 steps per second, 400 and 800 converged on tier 1 and throughput, with waiting's interval just past its 20 % margin, and 200 failed on tier 1, 0.075 against 0.005 mover-seconds per run, where a mover inside the clearance of a neighbor moving away from it accelerated toward that neighbor at the limit every step.

## Guarantee check: the baseline before step 6 (2026-12-05)

Until step 6 the candidates ran without the guarantee, and the check failed by design. The baseline, measured on 2026-12-05 in one build (Kinetra `d03eb7d`), per run pooled over the floors; tier 1 and its causes in mover-seconds (contacts in pair-seconds), at each variant's step:

| Variant | Tier 1 | Cut by a neighbor | by a border | after an infeasible solve | Contacts, mover–mover | mover–border | Infeasible solves |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal, SAFETY STOP, 200 (baseline) | 0.0069 | 0.0069 | 0 | 0.0043 | 0 | 0 | 84.2 |
| without SAFETY STOP, 200 | 0.0030 | | | | 0.0015 | 0.0015 | 87.2 |
| without SAFETY STOP, 400 / 800 / 1600 | 0 | | | | 0 | 0 | 85.6 / 76.2 / 91.0 |

Against the baseline, without SAFETY STOP: at 200 tier 1 fails (10 of 150 runs with a contact), products −0.5 % [−3.2, +0.8], *inconclusive*; at 400 tier 1 passes, products −0.4 % [−1.2, +0.3], *inconclusive*; at 800 tier 1 passes, products −1.0 % [−1.8, −0.3], *worse*; at 1600 both gates pass, products 0.0 % [−0.7, +0.8]. Waiting +8.7 %, +20.9 %, +27.5 % and +13.3 % of 94.9 s per mover-hour with a goal, the last three *inconclusive* or *worse* as reported. The file exits 1.

**Exact predicates** (`"geometry": {"exactPredicates": true}`, step 3), Reciprocal with SAFETY STOP at the default step, change nothing on the same 150 runs: every metric equals the baseline's run for run. The filtered predicates decide every sign as the exact ones do on these floors, so step 3 explains none of tier 1.

What it shows: every cut of tier 1 with SAFETY STOP is a neighbor's, 62 % of them in a tick whose reciprocal avoidance was infeasible; no border cut one. Infeasible solves are common, about 85 mover-seconds per run at every step, and let a pair close by the minimax relaxation: SAFETY STOP turns that into a cut, and without it into a contact at the default step. The causes are the columns `border_stop_ticks`, `infeasible_stop_ticks`, `border_contact_ticks` and `infeasible_solves` of `runs.csv`, and the descriptive metrics `pair_stop_mover_s`, `border_stop_mover_s`, `infeasible_stop_mover_s`, `pair_contact_s`, `border_contact_s` and `infeasible_solve_mover_s`.

## Guarantee check: with the guarantee (2026-12-05)

**With the guarantee** (`"geometry": {"guaranteedAvoidance": true}`, step 6), measured on 2026-12-05 in one build with the baseline (Kinetra `d03eb7d`), the check passes at every step, at 1600 within 2 %:

| Step | Tier 1 `at_most 0` | Products per hour, 893.4 baseline | Waiting per goal-hour, 94.9 baseline | Ticks per second | Unguarded, mover-s per run |
| --- | --- | --- | --- | --- | --- |
| 200 | 0 in every run, passes | +1.2 % [+0.3, +1.9], not worse | +67.0 % [+43.7, +98.9] | −20.0 % | 0.044 |
| 400 | passes | +1.2 % [+0.2, +2.1], not worse | +66.7 % [+41.6, +102.1] | −11.1 % | 0.065 |
| 800 | passes | +1.3 % [+0.6, +2.0], not worse | +48.5 % [+33.9, +62.7] | −11.9 % | 0.049 |
| 1600, 30 seeds | passes | −0.2 % [−3.2, +1.6], inconclusive within 1 % | +87.6 % [+55.5, +136.3] | −10.7 % | 0.028 |
| 1600, 60 seeds (`guarantee-1600.json`) | 0 in all 300 runs, passes | −0.1 % [−1.9, +1.2] of 892.8, not worse within 2 % | +97.4 % [+71.0, +131.3] | | |

No run has a contact, a cut or an invariant violation. At 1600 the interval reaches below the 1 % margin through `8640x4800` alone: −1.2 % [−3.0, +0.6] on 30 seeds and −1.3 % [−2.7, 0.0] on 60 (2,028 against 2,002 products per hour, 35 of 60 seeds lose), where waiting rises by +229 % [+201, +257]; every other floor gains, and `8640x4800` stays within ±1 % at 200, 400 and 800. Sixty seeds left 1 % *inconclusive*, so 1600 is gated at 2 %, decided on 2026-12-05 as for Demo: the guarantee wins at no contact and a limited loss of throughput, and waiting is reported. The waiting in dense traffic on the largest floor goes to [#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246) (planning and assignment) as a measure of its baseline. Waiting rises by half to nine tenths at every step: the hard constraints brake pairs that the ORCA planes alone let close. Infeasible solves of the ORCA planes stay at 72 to 79 mover-seconds per run; under the guarantee they relax the planes only, never a hard constraint. Both files exit 0. The slower avoidance took 3,453 s on four threads for the five variants, so 1600 has its own file and budget.

The first attempt kept a mover within SAFETY STOP's 0.001 mm border gap of a border: each border a box moved beyond it by the clearance less the gap and shortened at its ends. It touched in 37 to 52 of 150 runs per step, every contact a mover's corner coming diagonally at the corner of a block past the shortened ends. Within a clearance above the gap no fixed shape closes such a corner while letting a mover slide along both of its sides within the gap, so a border is now kept the clearance from, as a neighbor is.

## Mutation check (2026-12-05)

Measured on 2026-12-05 (Kinetra `da55585`, Linux, GCC, Release, 1,500 runs in 62 minutes on four threads), tier 1 in mover-seconds per run, against Reciprocal with SAFETY STOP at the default step (tier 1 0.0069, 893.4 products per hour):

| Variant | Pooled | `test-environment` | `1680x960+` | `3840x2400` | `4320x2400` | `8640x4800` | Runs with contact | Contact gate | Products per hour |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Guaranteed, 200 / 400 / 800 | 0 | 0 | 0 | 0 | 0 | 0 | 0 of 150 each | passes | +1.2 %, +1.2 %, +1.3 %, not worse |
| `drop_hard_constraint`, 200 | 196.8 | 14.2 | 0.03 | 136.7 | 817.8 | 15.4 | 123 | fails | −5.1 % [−8.0, −2.9], worse |
| `drop_hard_constraint`, 400 | 139.4 | 39.8 | 0.07 | 78.6 | 567.5 | 10.9 | 125 | fails | −5.9 % [−10.8, −2.6], worse |
| `drop_hard_constraint`, 800 | 121.3 | 11.7 | 0.02 | 111.2 | 477.3 | 6.3 | 124 | fails | −4.1 % [−5.9, −2.6], worse |
| `minimax_relaxation`, 200 | 24.3 | 0.16 | 0 | 22.0 | 83.2 | 16.4 | 88 | fails | +0.5 % [−0.5, +1.4], not worse |
| `minimax_relaxation`, 400 | 33.7 | 0.11 | 0 | 5.8 | 113.3 | 49.6 | 89 | fails | −3.6 % [−8.0, −0.4], worse |
| `minimax_relaxation`, 800 | 50.4 | 0.30 | 0 | 14.5 | 85.1 | 152.0 | 104 | fails | +0.1 % [−1.2, +1.4], inconclusive |

The file exits 1: every guaranteed variant passes both gates, its figures those of the [guarantee check](https://github.com/SMB-M87/Kinetra-Lab/blob/43c6654d61ce7e763900d351d7e44498f83e074f/labs/i4sim/tests/README.md#guarantee-check) at each step, so `none` leaves the guarantee as it was; every mutation fails the contact gate at every step. Nearly every contact of a mutation is a mover against a border (mover pairs 0.0007 pair-seconds per run, with the dropped constraint at 200 only): borders are hard-only, without an ORCA plane, so a border's hard constraint is often the tightest one dropped, and the first plane the relaxation gives up, while between movers the ORCA planes still keep most pairs apart.
