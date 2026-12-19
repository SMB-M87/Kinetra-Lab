# i4sim motion benchmark baselines

*Moved from [`docs/wiki/i4sim-motion-benchmark-baselines.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/docs/wiki/i4sim-motion-benchmark-baselines.md) at commit 8bd146f.*

The measurements that the [i4sim test guide](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md) held until 2026-12-03, kept as a record when that guide was trimmed to its core ([#242](https://github.com/SMB-M87/Kinetra-Lab/issues/242)). They were measured with the [motion benchmark](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md#motion-benchmark) and the [sweeps](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md#sweeps) on the dates they name; the code has moved on since, so they compare only with runs of the same date and options.

## Motion benchmark, 50,000 ticks

The baselines below were measured with `--ticks 50000` and before SAFETY STOP existed: pass `--ticks 50000 --no-safety-stop` to compare with them.

**Baseline for roadmap phase 7**, measured on 2026-11-19 (Release, 50000 ticks, recovery and traffic policies off). Each cell shows predictive passing **off / on**; stuck movers show the count at the end in parentheses.

| Profile | Blueprint | Seed | Completed | Contacts | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal | test-environment | 42 | 10 / 10 | 0 / 0 | 24006 / 25041 | 1 (1) / 1 (1) | 4 (1) | 0 |
| Reciprocal | test-environment | 915839214 | 16 / 16 | 0 / 0 | 12872 / 10842 | 2 (1) / 1 (1) | 5 (0) | 0 |
| Reciprocal | 3840x2400 | 42 | 59 / 59 | 0 / 0 | 1583 / 3095 | 0 / 0 | 11 (5) | 0 |
| Reciprocal | 3840x2400 | 915839214 | 61 / 61 | 0 / 0 | 651 / 3177 | 0 / 0 | 7 (3) | 0 |
| Reciprocal | 8640x4800 | 42 | 95 / 99 | 0 / 0 | 48187 / 45668 | 6 (0) / 6 (0) | 244 (87) | 0 |
| Reciprocal | 8640x4800 | 915839214 | 93 / 103 | 0 / 0 | 64702 / 58203 | 15 (1) / 10 (2) | 219 (74) | 0 |
| Improved | test-environment | 42 | 16 / 15 | 53 / 42 | 278 / 1814 | 0 / 1 (1) | 3 (1) | 0 |
| Improved | test-environment | 915839214 | 16 / 14 | 204 / 222 | 288 / 2071 | 0 / 1 (0) | 4 (4) | 0 |
| Improved | 3840x2400 | 42 | 59 / 57 | 3 / 3 | 634 / 1168 | 0 / 0 | 9 (2) | 0 |
| Improved | 3840x2400 | 915839214 | 59 / 59 | 0 / 6 | 962 / 1547 | 1 (0) / 1 (0) | 8 (5) | 0 |
| Improved | 8640x4800 | 42 | 98 / 96 | 384 / 767 | 2595 / 34343 | 2 (0) / 4 (0) | 242 (96) | 17 |
| Improved | 8640x4800 | 915839214 | 99 / 101 | 726 / 823 | 2953 / 33940 | 4 (1) / 6 (0) | 224 (89) | 5 |

On `8640x4800`, a run took about 9–10.5 s with passing off and 13–14.5 s with passing on, for both profiles; part of the Reciprocal runs shared the machine with a compile. Completed products and contacts equal the [predictive passing baseline of 2026-11-18](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-18-quality-roadmap#predictive-passing-baseline), so recording and measuring changed nothing. What the new columns show:

- Reciprocal on `test-environment` ends with one stuck mover for both seeds, with and without passing, so a stuck mover alone does not explain the 10 products of seed 42 against 16. Seed 42 does wait about twice as long.
- With passing on, Improved waits 11–13 times longer on `8640x4800`, but only 17 and 5 of its 767 and 823 contacts start while a participant is in a plan.
- On `8640x4800`, about 35–40% of the plans end without completing.
- Under Reciprocal, passing raises the completed products on `8640x4800` from 95 and 93 to 99 and 103 without a contact; the other four runs complete the same number. Under Improved the results are mixed and contacts increase. That is why the policy stays optional.

**After roadmap phase 7** (guarded passing), measured on 2026-11-21 with the same runs. Passing off is unchanged tick for tick; each cell shows passing **off / on** with the guard. The phase 7 [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result) compares them with passing on before the guard.

| Profile | Blueprint | Seed | Completed | Contacts (episodes) | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal | test-environment | 42 | 10 / 10 | 0 / 0 | 24006 / 23983 | 1 (1) / 1 (1) | 3 (1) | 0 |
| Reciprocal | test-environment | 915839214 | 16 / 16 | 0 / 0 | 12872 / 10663 | 2 (1) / 1 (1) | 3 (0) | 0 |
| Reciprocal | 3840x2400 | 42 | 59 / 60 | 0 / 0 | 1583 / 1358 | 0 / 0 | 6 (1) | 0 |
| Reciprocal | 3840x2400 | 915839214 | 61 / 63 | 0 / 0 | 651 / 1811 | 0 / 0 | 6 (1) | 0 |
| Reciprocal | 8640x4800 | 42 | 95 / 100 | 0 / 0 | 48187 / 41273 | 6 (0) / 11 (1) | 236 (127) | 0 |
| Reciprocal | 8640x4800 | 915839214 | 93 / 104 | 0 / 0 | 64702 / 33500 | 15 (1) / 11 (0) | 220 (93) | 0 |
| Improved | test-environment | 42 | 16 / 16 | 53 (9) / 134 (11) | 278 / 633 | 0 / 0 | 2 (2) | 0 |
| Improved | test-environment | 915839214 | 16 / 16 | 204 (12) / 203 (11) | 288 / 872 | 0 / 0 | 3 (2) | 0 |
| Improved | 3840x2400 | 42 | 54 / 59 | 1 (1) / 2 (1) | 853 / 1042 | 1 (0) / 1 (0) | 7 (2) | 0 |
| Improved | 3840x2400 | 915839214 | 60 / 55 | 18 (4) / 1 (1) | 1055 / 1402 | 1 (0) / 2 (0) | 5 (4) | 0 |
| Improved | 8640x4800 | 42 | 98 / 99 | 384 (71) / 350 (55) | 2595 / 18281 | 2 (0) / 3 (0) | 212 (116) | 0 |
| Improved | 8640x4800 | 915839214 | 99 / 102 | 726 (78) / 355 (43) | 2953 / 16117 | 4 (1) / 3 (0) | 197 (108) | 0 |

- Reciprocal with passing on completes as many products as without, or more, in all six runs, without a contact, and waits less on `8640x4800`; with seed 42 more movers are stuck at some point (11 against 6).
- Improved has no contact in a plan any more; on `8640x4800` it touches less than without passing (350 and 355 against 384 and 726). Its contacts elsewhere come in episodes of one pair beside a parked mover, which also occur without passing, so Improved stays mixed.
- About half of the plans on `8640x4800` end without completing, mostly as `obstructed`: the guard gives up a maneuver that traffic around it no longer allows.

**After Kinetra#69** (border face horizon), measured on 2026-11-27 with the same runs. With passing off, two rows of the table above change and every other row is equal tick for tick. The passing-on cells were measured again only for these two rows. Each cell shows passing **off / on**:

| Profile | Blueprint | Seed | Completed | Contacts (episodes) | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Improved | 3840x2400 | 42 | 59 / 59 | 3 (2) / 3 (2) | 634 / 700 | 0 / 0 | 6 (1) | 0 |
| Improved | 3840x2400 | 915839214 | 59 / 59 | 0 (0) / 4 (4) | 962 / 1056 | 1 (0) / 1 (0) | 6 (2) | 0 |

With passing off, both rows match the 2026-11-19 baseline again. Why they move, and what changes with RECOVERY on, is in the [design document](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-recovery-corner#verification).

**Parking traffic**, Reciprocal, the same 50000-tick runs, parking traffic **off / on**:

| Blueprint | Seed | Completed products | Contacts |
| --- | --- | --- | --- |
| test-environment | 42 | 10 / 15 | 0 / 0 |
| test-environment | 915839214 | 16 / 16 | 0 / 0 |
| 3840x2400 | 42 | 59 / 57 | 0 / 0 |
| 3840x2400 | 915839214 | 61 / 62 | 0 / 0 |
| 8640x4800 | 42 | 95 / 108 | 0 / 0 |
| 8640x4800 | 915839214 | 93 / 112 | 0 / 0 |

The interlock keeps a returning mover from sealing in a neighbor that is about to leave. It raises throughput in four runs, keeps one and lowers one, so it is not a universal improvement and stays optional.

Junction and corridor traffic change none of these six results: the three layouts contain no junction or corridor that the detectors accept. Their behavior is established by the [crossing](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md#demonstrations) and [corridor](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md#demonstrations) fixtures instead.

## Make-way sweep

The make-way sweep runs the same configuration on `test-environment` at 400, 800 and 1600 steps per second for 1,500 simulated seconds, with the eight seeds in which a mover that had made way locked on its way after its trip and stayed under MAKE WAY: 24 runs in about 40 seconds. Until 2026-11-30 six of them stopped producing for good and two lost four and five minutes, 98.8, 83.2 and 81.1 products per run at the three steps; now 109.0, 107.6 and 106.9, the least 102. The lock does not show at the default step ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)).

## Convergence sweeps

The convergence sweep runs the defaults at 200, 400, 800 and 1600 steps per second (2, 1, 0.5 and 0.25 mm per step at the top speed) on the standard sweep's five floors and five seeds for 250 simulated seconds: 100 runs in 71 seconds on the same machine, against a budget of 120. A run of 250 s is chaotic, so the sweep compares means per mode and floor, not runs. Measured on 2026-11-30 ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#verification)):

| Step | Products per run | `8640x4800` | Seconds in SAFETY STOP | Stuck at the end |
| --- | --- | --- | --- | --- |
| 200 | 52.0 | 112.8 | 37.7 | 0 |
| 400 | 51.7 | 113.2 | 19.1 | 1 |
| 800 | 51.6 | 111.8 | 22.4 | 0 |
| 1600 | 52.2 | 112.2 | 15.4 | 2 |

The products agree at every step and on every floor, and no mode touches. Until 2026-11-30 `8640x4800` fell to 23.8 products per run at 1600: near its goal a mover moved less in a step than a float position above 4096 mm can hold, and stood still 0.004 mm short of arriving. A position now keeps what its moves leave over ([invariants](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/README.md#invariants-and-contracts)).

`convergence-profiles.json` does the same for the other profiles and policies: Original, RVO, Reciprocal, Reciprocal with parking, junction and corridor traffic, Improved with predictive passing and Improved without SAFETY STOP, each at the four steps, on the same floors and three seeds: 360 runs in about six and a half minutes on the same machine, against a budget of 600 seconds. Products per run at 200, 400, 800 and 1600 steps per second, on `main` before the change and after it:

| Mode | On `main` | After |
| --- | --- | --- |
| Original | 53.8, 53.0, 53.8, 38.3 | 53.7, 52.5, 53.7, 53.9 |
| RVO | 39.3, 38.2, 39.0, 33.2 | 38.3, 39.0, 39.2, 40.6 |
| Reciprocal | 50.1, 50.0, 50.2, 34.3 | 50.9, 49.9, 49.6, 49.7 |
| Reciprocal with traffic | 52.1, 52.1, 52.1, 35.9 | 51.3, 51.8, 50.4, 52.2 |
| Improved with passing | 50.9, 50.8, 50.6, 34.4 | 51.7, 51.3, 51.5, 51.1 |
| Improved without SAFETY STOP | 51.8, 51.1, 51.9, 33.7 | 51.4, 51.5, 51.5, 51.8 |

On `main` every one of them lost its products on `8640x4800` at 1600, for the same reason. Two measures still move with the step while the products do not. Without SAFETY STOP Improved's contacts vary several-fold between steps ([open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#open-points)). And the mover-seconds waiting grow at finer steps under Original and Reciprocal, for two different reasons ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#design)):

- **Under Original it is the measure.** A mover waits while it moves slower than 10 mm/s, by the speed of one step. Original's acceleration in a standoff is the full force one way or the other, which changes the velocity by 120 mm/s in a default step: a mover that stands still alternates between -80 and 160 mm/s and does not count. Measured by displacement over windows of 0.1 s, Original waits 1,189, 1,206 and 1,417 mover-seconds at 200, 800 and 1600 steps per second over 30 runs, where the sweep's measure counts 173, 370 and 983.
- **Under Reciprocal it is the movers, at the default step.** Both measures agree: 1,883, 3,454, 3,952 and 3,983 mover-seconds at 200, 400, 800 and 1600 over the same runs, with 58.7, 57.4, 57.6 and 56.7 products per run. The finer steps agree with each other; at 200 steps per second the movers wait half as long. SAFETY STOP is not the cause and the right-hand bias of a mover at rest is a part of it; the rest is not known.

So Original's waiting does not compare across steps, and Reciprocal's at the default step is about half of what a finer step gives. Both sweeps are reports: nothing in them fails when a step does not converge. The cases that fail are the pressure suite's, on its short scenarios ([golden and pressure lines](https://github.com/SMB-M87/Kinetra-Lab/blob/8bd146f08d04b36cf6d04dc49945cf6f9c74be3f/labs/i4sim/tests/README.md#golden-and-pressure-lines)).
