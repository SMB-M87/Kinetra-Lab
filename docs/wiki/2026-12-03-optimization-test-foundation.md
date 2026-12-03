# Optimization 1: a test foundation that measures better, not different

Status: proposed · Issue: [#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243) · Related: [refactor program](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program), [convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks), [sweeps](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-sweeps), [motion benchmark baselines](https://github.com/SMB-M87/Kinetra-Lab/wiki/i4sim-motion-benchmark-baselines)

The optimization track ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243) to [#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248)) replaces integrators, geometry, avoidance, planning and AI in all three labs. Each of those changes is meant to change behavior, so today's tests, which pin behavior, cannot say whether it got better. This document designs the foundation that can: invariants and metamorphic tests that hold for any correct implementation, one statistical harness for i4sim, Dotio and Demo, the objective each lab is judged by, and a waiting measure that holds at every step. It is the design step of #243 and changes no code. Every load-bearing choice is left open under [Open decisions](#open-decisions), with options and a recommendation, for the user to settle.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [What the later optimizations need](#what-the-later-optimizations-need)
- [Design](#design)
  - [Goldens after the refactor](#goldens-after-the-refactor)
  - [Invariants](#invariants)
  - [Metamorphic tests](#metamorphic-tests)
  - [The statistical harness](#the-statistical-harness)
  - [The objective of each lab](#the-objective-of-each-lab)
  - [The waiting measure](#the-waiting-measure)
- [Plan in pull requests](#plan-in-pull-requests)
- [Open decisions](#open-decisions)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Open points](#open-points)

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

**Every test that pins behavior fails on every improvement.** Lab's safety net is recordings: i4sim's golden lines and pressure lines, the standard sweep's recording (`labs/i4sim/sweeps/standard.recording.csv`, compared byte for byte with event-log fingerprints), Dotio's fingerprint and characterization, and Demo's scene and crowd characterizations, each a fingerprint of the whole state. They answer one question, *did anything change?*, which is the right question for the refactor program: a split may change no recorded result ([refactor program](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program)). An optimization changes results on purpose, so the same recordings fail for a better change and a worse one alike, and the new lines are recorded by hand with nothing that says they are better.

**The measurements that exist are reports, three of them, with means of a few seeds.**

| Lab | What exists | What it lacks |
| --- | --- | --- |
| i4sim | `kinetra_i4sim_sweep` ([tests/sweep.cpp](../../labs/i4sim/tests/sweep.cpp)): a JSON sweep file of modes × floors × seeds, run on every hardware thread, results independent of the thread count, `runs.csv`, a summary per mode (mean, minimum, maximum), `--compare DIR` for equality, a replay command per run. Every mode runs the same floors and seeds, so modes are already paired by seed. `kinetra_i4sim_motion_benchmark` for ticks per second | No difference per pair, no interval, no effect size; `--compare` only says equal or not; a comparison between two builds (a code change, not a mode) is done by hand; `1680x960-` stops at its 50-second cap (10,000 ticks at the default step) while the others run 250 s, so it is left out of the standard sweep |
| Dotio | `kinetra_dotio_behavior_benchmark` ([behavior_benchmark.cpp](../../labs/dotio/tests/behavior_benchmark.cpp)): a scripted player, three difficulties, 12 seeds, rates per minute (pursuits found, stuck episodes, wall overlaps, …), headless UPS, a fingerprint | One thread; totals over all seeds, so no spread between seeds and no pairing with another build |
| Demo | Characterizations (fingerprints and counts per scenario) and soak runs | No benchmark at all: nothing measures whether a crowd moves better |

The convergence checks showed what a mean over a few seeds hides: the profile sweep's three seeds on five floors made Reciprocal's waiting grow with a finer step, and only 30 runs per step showed that the default step was the outlier ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-reciprocal-the-movers-at-the-default-step)).

**The waiting measure moves with the step.** `waiting_for_progress()` ([flow_metrics.h](../../labs/i4sim/include/i4sim/simulation/flow_metrics.h)) reads the speed of one step. Under Original a mover in a standoff alternates between -80 and 160 mm/s at 200 steps per second while it stands within 1 mm, and never counts as waiting; at the default step the measure misses six sevenths of Original's standing still ([measure](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-original-the-measure)). A measure that changes with the step cannot judge the numerical work of #244.

**i4sim's "no contacts" is SAFETY STOP's cut, not the method.** SAFETY STOP shortens every move that would come within 0.05 mm of a neighbor ([README](../../labs/i4sim/README.md)), so contacts are zero by construction for any steering. Each cut means steering would have touched; a contact count of zero says nothing about the steering being judged.

## Goals and non-goals

Goals:

- Say what judges an optimization once the goldens only guard refactors.
- Invariants and metamorphic relations per lab, concrete enough to become test cases.
- One harness for all three labs: a selectable scenario, seed and tick budget, headless on every thread, baseline against candidate on paired seeds, with confidence intervals and effect sizes; its interface, output, place, and how it takes over i4sim's sweep, Dotio's benchmark and Demo's missing one.
- The objective of each lab: i4sim's as #243 states it, proposals for Dotio and Demo.
- A waiting measure by displacement over a window in seconds.
- A plan in small pull requests, each with what it proves.

Non-goals:

- Any code, test or recording change; this document is text only.
- The convergence checks per lab (#244), the guarantees of geometry and avoidance (#245), planning (#246, #247) and tuning by search (#248). The harness is built so they can use it; they are not designed here.
- Deciding the open choices. They are listed with a recommendation each.

## What the later optimizations need

The foundation is judged by whether the next five issues can use it without a foundation of their own.

| Issue | Needs from the foundation |
| --- | --- |
| [#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244) numerical foundation | The step as a variant dimension (i4sim's sweep has it: `stepsPerSecond`), equivalence tests between steps per lab, a waiting measure that does not move with the step, and scale-relative tolerances, which the scaling relation below exposes |
| [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245) geometry and avoidance | A count of SAFETY STOP's cuts as the first tier of i4sim's objective, so that "an assertion that never fires" is a measured zero; the no-overlap invariant every tick in every lab |
| [#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246) planning in i4sim | Comparison between two builds (plain A* as the baseline), throughput and waiting as tiers, standstill and stuck counts, the worst seed |
| [#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247) paths and fields in Demo and Dotio | Demo's benchmark (scenarios, crowd throughput, formation error for Fleet) and Dotio's pursuit statistics per seed |
| [#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248) game theory and tuning | A harness callable many times by a search (CMA-ES, Bayesian optimization), with the worst seed per variant as a first-class result for minimax robustness; Dotio's strength per difficulty |

## Design

### Goldens after the refactor

The recordings stay, with one job: **a change that claims to keep behavior keeps every line.** That is every refactor, every move of a mechanism into Kinetra and every speed-up that is not meant to change a result. A change that changes behavior on purpose re-records them in a commit of its own, which says only *recorded anew*, so the review sees the behavior change separately from the code ([D1](#d1-goldens-on-an-optimization-pull-request)).

What judges an optimization is three layers, each of which holds for a correct implementation whatever its exact trajectory:

| Layer | Question | Fails when | Where it runs |
| --- | --- | --- | --- |
| Invariants | Is every state legal? | A single tick of a single run breaks a rule | In the harness on every run, and in ordinary test cases on short scenarios |
| Metamorphic relations | Does a transformed world give the transformed result? | The relation breaks beyond its tolerance | Short scenarios as test cases; long runs as equivalence tests in the harness |
| The objective | Is the candidate better, by the lab's ordering, with confidence? | The candidate is worse on the first tier that differs | The harness, baseline against candidate on paired seeds |

The goldens catch accidental change; these layers judge intended change. Neither replaces the other.

### Invariants

An invariant is checked after every tick of every run the harness makes, as a counter of violations per run, so that a violation names its run, its tick and its replay command. A run with a violation is a failure of the candidate, whatever its objective says.

| Invariant | i4sim | Dotio | Demo |
| --- | --- | --- | --- |
| No overlap | No two mover boxes overlap and no mover crosses a border: contacts per run, from the existing `ContactTracker`; with SAFETY STOP on this is zero by construction, so the objective counts the cuts instead ([D6](#d6-what-proves-no-contacts-in-i4sim)) | No enemy reaches more than 2 legacy pixels into a wall cell (the benchmark's `overlap_tolerance`), no two enemies overlap beyond the same depth | No two moving bodies overlap deeper than a tolerance (the characterizations' "no deep overlap"); Demo is not collision-free, so touching is measured, not forbidden ([D11](#d11-demos-objective)) |
| Finite and bounded motion | Positions finite and on the floor, speed at most the top speed (400 mm/s), acceleration at most the force (24,000 mm/s²) | Positions finite and in the resident window, speeds within the state's limit | Finite motion and no exhausted sweep budget (the crowd invariants that exist) |
| Conservation | Every generated product is in exactly one place: a producer's queue, a mover or completed | Pool counts within their sizes (666 enemies, 666 arrows, 20 bolts); a route-following enemy has a route | The population kept: every agent maps to one body and back (the existing mapping check) |
| Determinism | The same scenario, seed and variant give the same event-log fingerprint: twice in one process, on one thread and on many, and on Linux and Windows | The same seed gives the same fingerprint, also under the harness's threads | The same seed, viewport and commands give the same fingerprint |
| Symmetry | In a scenario symmetric under a transformation the outcome is symmetric: `pressure-simultaneous`'s four movers arrive at the same time (they do: 4.815 s each at 200 steps per second) | In a mirror-symmetric arena with a player on the axis, enemies on both sides behave alike in distribution | Corridor's and Crossing's two groups take equally long in distribution; Circle's sixteen agents arrive within a tolerance of each other |

Determinism across threads is already a property of i4sim's sweep; the harness checks it as an invariant by running a sample of runs twice, once alone ([test plan](#test-plan)). The symmetry rows with *in distribution* are equivalence tests of the harness, not exact checks, because tie-breaking by index and grid neighbor order are not symmetric.

### Metamorphic tests

A metamorphic relation transforms a world and states what the run must then give, without knowing the right answer. Each one catches a class of bug no golden can: a hidden absolute constant, an origin dependence, a preferred direction, an order dependence.

**What can be exact.** Floating-point arithmetic is exact under three transformations: scaling by a power of two (every product, sum, quotient and square root scales exactly, barring overflow and subnormals), negating a coordinate and swapping two coordinates. A world scaled by 2^k, with every length and speed scaled the same, must therefore give a **bit-identical** run, positions times 2^k. Translation, and a mirror about any axis but zero (`x → W - x`), round differently, so a long chaotic run diverges after seconds ([convergence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-convergence#decisions)): those relations hold on short scenarios within a tolerance, as the convergence checks hold between steps, and on long runs in distribution, as an equivalence test of the harness ([D13](#d13-which-metamorphic-relations-are-exact-gates)).

**Mirroring flips handedness.** i4sim's Reciprocal adds a right-hand bias (`passing_bias`), and Kinetra's reciprocal avoidance has one. A mirrored world with the same rule is a different world: its movers pass on the other side of the mirrored traffic. Rotations by 90° and 180° keep handedness and keep axis-aligned boxes axis-aligned, so they are the orientation-preserving relations to start with; a mirror needs the side as a parameter ([D13](#d13-which-metamorphic-relations-are-exact-gates)).

| Relation | i4sim | Dotio | Demo |
| --- | --- | --- | --- |
| Scale by 2^k | Floor, boxes, routes, speeds and accelerations ×2^k, and every length in `simulation_constants.h` and `FlowLimits` (the 0.05 mm gap, the 2 mm clearance, the 10 mm arrival distance) and Kinetra's tolerances: the event log equal, positions ×2^k bit for bit. Needs a length scale on those constants; every constant that does not scale is a finding for #244's tolerance policy | Not applicable: a raster of fixed cells, speeds in legacy pixels per update | Radii, speeds, gravity and Kinetra's physics constants ×2^k on an arranged scene: bit for bit. Expected to expose absolute constants in `World::step` first, so the relation starts as a Kinetra test |
| Rotate by 90° or 180° | Floor, stations and paths rotated: the pressure scenarios give the same passing plans and arrival times within 0.05 s (the convergence checks' tolerance); long runs give products per hour equivalent within a margin | An authored arena rotated, with the scripted player's walk rotated: pursuit statistics equivalent | Corridor, Crossing, Doorway, Bottleneck and Circle rotated: legs per minute and overlap equivalent |
| Translate | The floor offset by a multiple of the grid cell (1,024 mm, then 2^20 mm): short scenarios within the tolerance. A large offset measures the precision lost by float coordinates far from the origin | A shift of the resident window (16-cell steps, `world_offset()`) changes no enemy's behavior beyond float tolerance | An arranged scene offset by a whole number of chunks: within the tolerance |
| Mirror | Only with the passing side as a parameter, mirrored with the world | An arena mirrored, with its player script: equivalent in distribution (no side rule) | With the avoidance's side as a parameter of Kinetra |
| Relabel | Movers permuted in the blueprint, which permutes priorities: products per hour equivalent in distribution | Enemy slots permuted: pursuit statistics equivalent | Agents added in another order, which changes the world's order ([Demo's invariants](../../labs/demo/README.md#invariants-and-contracts)): legs per minute equivalent |
| Common random numbers | The workload draws from `Production`'s own generator, so the n-th product's kind is the same for every variant whatever the motion does; the harness keeps that a property, because the pairing rests on it | The scripted player has its own generator, seeded from the run's seed | Agents' random sequences come from the seed, not from the order of draws in a tick |

### The statistical harness

#### What it does

One program runs an **experiment**: every variant × scenario × seed of one lab, headless, each run its own simulation on its own thread, results in the order of the matrix whatever thread finishes first. It is i4sim's sweep, generalized, with three additions: other labs through an adapter, invariants observed every tick, and a paired statistical comparison of each candidate with the baseline, within one build or across two.

```mermaid
flowchart LR
    E[experiment.json] --> R[runner: variants x scenarios x seeds on N threads]
    A[lab adapter: i4sim, Dotio or Demo] --> R
    R --> C[runs.csv, run.json]
    C --> P[paired comparison]
    B[baseline runs.csv, other build] --> P
    P --> O[comparison.csv, report.md, verdict]
```

*Takeaway:* the runner and the statistics know no lab; an adapter knows its scenarios, its variants and its metrics. A comparison needs only two `runs.csv` files with the same experiment, so a baseline from `main` and a candidate from a branch compare as two modes do.

#### Experiment file

The sweep file, generalized. A **scenario** is what a run is played on (an i4sim floor, a Dotio difficulty or arena, a Demo scenario with its agent count); a **variant** is what is being compared (an i4sim `motion` object as today's sweep modes, Dotio's tuning, Demo's tuning and models).

```json
{
  "lab": "i4sim",
  "description": "Standard i4sim experiment",
  "seconds": 600,
  "warmupSeconds": 60,
  "budgetSeconds": 300,
  "scenarios": ["test-environment", "1680x960+", "1680x960-", "3840x2400", "4320x2400", "8640x4800"],
  "seeds": {"from": 1, "count": 30},
  "baseline": "reciprocal",
  "variants": {
    "reciprocal": {"profile": "reciprocal"},
    "reciprocal-traffic": {"profile": "reciprocal", "parkingTraffic": true, "junctionTraffic": true}
  }
}
```

- `seconds` is simulated time, so variants at different steps compare; the ticks follow from each variant's step, as `sweep_ticks()` does today. Blueprint time caps such as `1680x960-`'s 50 s are the session's, not the experiment's ([D9](#d9-blueprint-time-caps-in-the-harness)).
- `warmupSeconds` is left out of throughput and waiting, so a run is measured once the factory is filled ([D5](#d5-seeds-run-length-and-warm-up)).
- Seeds are a list or a range; every variant runs every scenario with every seed, which is the pairing.
- Unknown fields are errors, as in today's sweep files. The six i4sim sweep files are converted in the pull request that moves the sweep (`blueprints` → `scenarios`, `modes` → `variants`).

#### Command line

```sh
kinetra_bench run EXPERIMENT [--jobs N] [--output DIR] [--events]
                             [--variant V ...] [--scenario S ...] [--seed S ...] [--no-invariants]
kinetra_bench compare BASELINE_DIR CANDIDATE_DIR [--output DIR]
tools/bench/compare_with_main.sh EXPERIMENT      # builds origin/main beside the branch, runs both, compares
```

- `run` with an experiment of several variants compares each with `baseline` itself, and writes the report.
- `compare` pairs two outputs of the same experiment (same file hash) by scenario and seed, and refuses outputs of different experiments.
- Filters select runs exactly as today's sweep's do; each line of `runs.csv` carries the command that repeats its run alone.
- `--jobs` defaults to the hardware threads. A run shares no state with another; i4sim and Kinetra's simulation have no mutable global, which today's sweep already relies on.
- Exit status: 0 for a verdict *better* or *equivalent*, 1 for *worse*, 3 for *inconclusive*, 2 for invalid input or a failed run; a run with an invariant violation is a failed run.

*As fast as the machine allows* means: no window and no per-tick output, every hardware thread busy, results written by the main thread after the runs, event logs only on request, and invariant checks through Kinetra's broad phase so that they cost a fraction of a tick. `--no-invariants` exists only for timing.

#### Output

| File | Contents |
| --- | --- |
| `run.json` | The experiment's hash and text, Lab's and Kinetra's commits, build type, compiler, threads, machine, start time and wall time against `budgetSeconds` |
| `runs.csv` | One line per run: variant, scenario, seed, ticks, every metric of the lab (names with units: `products_per_hour`, `waiting_mover_s`, `safety_cuts`), invariant violation counts, the event-log fingerprint, `elapsed_ms`, `ticks_per_second`, the replay command |
| `summary.csv` | Per variant × scenario × metric: n, mean, standard deviation, median, minimum, maximum, the worst seed |
| `comparison.csv` | Per candidate × scenario (and pooled) × metric: n pairs, mean of baseline and candidate, mean difference with its 95% interval, relative change, effect size, wins/ties/losses, the correlation within pairs, the worst seed of the candidate |
| `report.md` | The verdict per tier of the lab's objective and the tier that decided, the rule-of-three bound for zero counts, and the table of decisive metrics, ready for a pull request's *Verification* |

`standard.recording.csv` and `--compare`'s equality stay: equality is the refactor's question, the comparison the optimization's.

#### Statistics

The noise the statistics deal with is not measurement noise: a run is deterministic, on any machine. It is the spread over seeds and scenarios, of which a mean of a few seeds samples too little.

- **Paired differences.** For each scenario s and seed i, `d = m(candidate) - m(baseline)`. Pairing removes what a seed and a floor contribute to both. On long chaotic runs a small change soon gives another trajectory, so the pairs decorrelate; the report shows the correlation within pairs, so a reader sees what the pairing bought.
- **Pooling over scenarios.** Scenarios differ by an order of magnitude (`test-environment` against `8640x4800`). Each scenario gets its own row; the pooled row is the mean of the log ratio `log(candidate / baseline)` for positive rates such as products per hour, reported as a percentage, and the scenario-stratified mean difference for counts that can be zero.
- **Intervals.** A 95% interval of the mean difference by a paired bootstrap that resamples seeds within each scenario, 10,000 resamples, from a fixed seed through Kinetra's random draws, so a report is reproducible to the digit ([D3](#d3-interval-method)). Fewer than ten pairs in a scenario are reported as too few, not given an interval.
- **Effect sizes.** The relative change in percent, which a reader of a factory understands, and the standardized paired difference `d_z = mean(d) / sd(d)`, which says whether a difference is large against the spread between seeds. Wins, ties and losses per pair beside them.
- **Zero counts.** Where a count must be zero (contacts, cuts, invariant violations), the report gives the rule-of-three bound: with no run of n showing one, the probability that a run shows one is below 3/n at 95% (150 runs: 2%).
- **Equivalence.** A metamorphic relation or a refactor that may change trajectories holds when the whole interval lies inside a margin around zero (two one-sided tests).
- **The worst seed.** Per variant and scenario, the seed with the worst decisive metric, with its replay command: the input for #248's minimax choice and the first run to look at.
- **Multiple comparisons.** Only the objective's tiers decide; every other metric is descriptive. Several candidates against one baseline correct their intervals (Holm), which matters once #248 searches many.

#### The verdict

The objective is an ordered list of tiers, each a metric with a direction and a margin. The verdict compares tier by tier:

1. A tier whose interval lies wholly on the better side of zero decides: *better*.
2. A tier whose interval reaches past the margin on the worse side decides: *worse*.
3. A tier whose interval lies inside the margin is *equivalent*; the next tier decides.
4. Otherwise *inconclusive*: more seeds, or the user decides.

The margins are the open part ([D4](#d4-the-verdict-rule-and-its-margins)). Speed (ticks per second) is not a tier by default: it is measured under a shared machine and is the subject of the engine's profiling, not of these issues ([D12](#d12-speed-in-the-verdict)).

#### Where it lives

By Lab's rules, statistics are mathematics and belong in Kinetra, and a runner without a game rule is a mechanism and belongs there too ([scope](../../.agents/README.md#scope)). The recommendation ([D2](#d2-where-the-harness-lives)) is:

| Part | Place | Why |
| --- | --- | --- |
| Paired statistics: bootstrap intervals, effect sizes, rule of three, equivalence | Kinetra, `kinetra/simulation/statistics.h` or a new headless `Kinetra::Experiment` library | Mathematics exists once, in Kinetra; #248's search uses the same functions |
| The runner: a matrix on a thread pool, ordered results, replay commands, `runs.csv` and the comparison | Kinetra, `Kinetra::Experiment` | It knows no lab; today's sweep code minus i4sim |
| The waiting windows | Kinetra, beside `StallDetector` | All three labs measure waiting or being stuck |
| The adapters: scenarios, variants, metrics, invariants per lab | Lab, in each lab's test helpers (`i4sim/testing`, `dotio/testing`, `demo/testing`) | They are the labs' rules |
| `kinetra_bench` | Lab, `tools/bench/`, a composition root that links the three adapters | One program; the boundary table gets a row |

#### What it takes over

| Today | In the harness |
| --- | --- |
| `kinetra_i4sim_sweep` and its six sweep files | The i4sim adapter: the same run (`run_motion()`), its columns, the same pairing by seed; the sweep files become experiments. Its `--compare` equality and the recording stay as the refactor's check |
| `kinetra_i4sim_motion_benchmark` | `kinetra_bench run` with `--jobs 1` for ticks per second; the benchmark can go once [performance](../performance.md) points at the harness |
| `kinetra_dotio_behavior_benchmark` | The Dotio adapter: its `Totals` become metrics per run, its difficulties scenarios, the scripted player stays; the cornered-enemy timing table stays a micro-benchmark of its own, since it times one situation and compares nothing |
| Demo's missing benchmark | The Demo adapter: the showcases (Maze to Swarm) and Terrain with an agent count, run headless through `demo::Simulation`, with the metrics of [Demo's objective](#demo) |
| `1680x960-`'s cap | The experiment's `seconds` ([D9](#d9-blueprint-time-caps-in-the-harness)), so the floor joins the standard experiment |
| The convergence sweeps | Experiments whose variants differ by `stepsPerSecond`, judged by equivalence: #244's convergence check per lab |

### The objective of each lab

#### i4sim

As #243 states it, lexicographic:

| Tier | Metric | Better | Notes |
| --- | --- | --- | --- |
| 1 | Contacts, proven by the method | Fewer, with zero the goal | With SAFETY STOP on, every cut it makes is a contact the method would have made; the tier counts those ([D6](#d6-what-proves-no-contacts-in-i4sim)). Under #245 this becomes the assertion that never fires |
| 2 | Throughput: completed products per hour | More | Over the run after the warm-up |
| 3 | Waiting: mover-seconds waiting by displacement, per mover-hour with an active goal | Less | [The waiting measure](#the-waiting-measure) |

Descriptive beside them: stuck movers at the end, contact episodes, passing plans and cancellations, acceleration change (smoothness), safety-stop ticks, ticks per second.

#### Dotio

Dotio is a game: "better" is about the enemies as opponents, and a maximum is wanted only at the top difficulty. The proposal ([D10](#d10-dotios-objective)), per difficulty:

| Tier | Metric | Better |
| --- | --- | --- |
| 1 | Validity: ticks overlapping a wall, stuck episodes per enemy-minute, route-following ticks without a route | Fewer |
| 2 | Pursuit success: pursuits that find the player, in % | Higher on Hard; on Easy and Medium within a band around today's value |
| 3 | Pursuit duration in seconds | Shorter on Hard; within a band otherwise |

Descriptive: damage to the player and deaths, time in each state, recoveries, time per tick and the slowest tick. #248 adds the distance from the maze's optimal capture value as a later tier.

#### Demo

Demo is not collision-free by design, and its scenarios have different purposes. The proposal ([D11](#d11-demos-objective)):

| Tier | Metric | Better | Scenarios |
| --- | --- | --- | --- |
| 1 | Deep overlaps (beyond the tolerance) and exhausted sweep budgets | Zero | All |
| 2 | Contact: pair-seconds in contact | Less | Showcases and Terrain |
| 3 | Throughput: legs completed per minute | More | Showcases (Maze to Chaos); formation error (distance to the slot) for Fleet and Swarm |
| 4 | Waiting by displacement | Less | Showcases and Terrain |

Gravity stays out of the objective: it shows the physics, not agents.

### The waiting measure

**Definition.** For each agent and each window of T seconds of simulated time, `[k·T, (k+1)·T)`, the window counts as waiting when, at every tick in it, the agent had an active goal, was not held and was farther than the arrival distance from its destination, and its position at the window's end lies within `v·T` of its position at the window's start. Waiting time is T times the number of such windows, in agent-seconds. With the prototype's values, T = 0.1 s and v = 10 mm/s (1 mm per window), it keeps today's threshold speed and arrival distance ([prototype](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-original-the-measure)).

**Why it holds at every step.** It reads positions at fixed simulated times, never a step's velocity. A finer step changes the trajectory only by its discretization error, so the measure converges with the trajectory; Original's alternating velocity in a standoff, which leaves the position within 1 mm, counts as waiting at every step. Measured on 30 runs: 1,189, 1,206 and 1,417 mover-seconds at 200, 800 and 1600 steps per second by displacement, against 173, 370 and 983 by speed ([table](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-original-the-measure)); the remaining growth at 1600 lies on `8640x4800` and is for #244.

**Choices inside it** ([D7](#d7-the-waiting-window)):

- Net displacement, not path length: path length counts an oscillation in place as motion, which is the error being fixed.
- Windows aligned to simulated time (tumbling), not one window per tick (sliding): one stored position per agent instead of a ring buffer, the same windows at every step. A window boundary falls on the first tick at or after `k·T`, so a step that does not divide T still works.
- A window whose conditions break partway does not count; a wait shorter than T is not seen. That is the price of a measure that holds at every step.

**Where it lives.** A Kinetra mechanism (`kinetra::ProgressWindows`), next to `StallDetector`: per agent the window's start position and whether its conditions held, observed after every tick with the simulated time. i4sim's waiting, Demo's waiting and Dotio's stuck episodes (today an anchor of 25 legacy pixels for 2 s) read it with their own T and v.

**What it replaces.** `waiting_for_progress()` feeds `waiting_ticks` in about twenty recorded lines, the benchmark's and the sweep's columns, and the inspector's wait rows (`current_wait_ticks`, `total_wait_ticks`). Whether the new measure replaces it at once or runs beside it is [D8](#d8-replacing-the-speed-based-waiting-measure).

## Plan in pull requests

Each step is one pull request, Kinetra first where it has an engine part. Steps 2 to 4 touch no frozen class of the refactor program and can start before it ends; steps 5 on wait for the lab's split.

| Step | Pull request | Proves |
| --- | --- | --- |
| 1 | This design, with the open decisions settled (docs) | The foundation the track builds on, accepted by the user |
| 2 | Kinetra: paired statistics (bootstrap interval, `d_z`, rule of three, equivalence, Holm) with contract tests | The intervals match reference values computed independently; the same seed gives the same interval; zero variance and too few pairs are handled |
| 3 | Kinetra: `ProgressWindows` with tests | A body oscillating in place counts as waiting at 200, 400, 800, 1600 and 3200 steps per second alike; a body moving at 11 mm/s never does; a goal change ends the window |
| 4 | Kinetra: `Kinetra::Experiment`, the runner moved out of i4sim's sweep without i4sim | Results do not depend on the thread count; output in matrix order; a throwing run is reported after every thread has stopped |
| 5 | Lab: `kinetra_bench` with the i4sim adapter, the sweep files converted | The standard experiment gives today's `runs.csv` columns unchanged (the recording compares equal): the move is a refactor |
| 6 | Lab: the comparison, `report.md` and `tools/bench/compare_with_main.sh` | An A/A comparison (baseline against itself) gives zero differences and *equivalent*; a known worse variant is found *worse* on the right tier (`original` against `reciprocal` on throughput; a variant without the departure check, measured to cost products) |
| 7 | Lab: i4sim's new metrics (products per hour, waiting by displacement, every safety cut) and invariants per tick | The new columns beside the old; the invariant counters zero on the standard experiment; a seeded violation (a mutation that lets a move skip SAFETY STOP) is caught with its replay command |
| 8 | Lab: the Dotio adapter | The fingerprint per seed equals the behavior benchmark's; its tables are reproduced from `runs.csv` |
| 9 | Lab: the Demo adapter and Demo's first benchmark | Determinism under threads; A/A equivalent; legacy steering against reciprocal avoidance gives a decided difference |
| 10 | Kinetra and Lab: power-of-two scaling, per lab where it applies | Bit-identical runs, or a list of constants that do not scale, each made a parameter in a refactor pull request of its own |
| 11 | Lab: rotation, translation and relabeling, per lab | Short scenarios within tolerance; long runs equivalent in the harness; any failure is a finding with its run |
| 12 | Lab: the waiting measure replaces `waiting_for_progress()` (if [D8](#d8-replacing-the-speed-based-waiting-measure) chooses so) | Recordings change once, with the user's approval; the convergence sweep shows the measure level across steps |
| 13 | The harness in CI on demand (if [D15](#d15-the-harness-in-ci) chooses so) | A labeled pull request gets its report from the workflow |

## Open decisions

Each decision has options, a recommendation and the trade-off. None is taken here.

### D1. Goldens on an optimization pull request

| Option | Trade-off |
| --- | --- |
| **A. Keep all; an optimization re-records them in a commit of its own** (recommended) | The refactor safety net stays whole and the next refactor starts from it; costs one mechanical commit per optimization |
| B. Keep only a small set (one golden per lab and the sweep recording) | Less to re-record; a later refactor has a thinner net |
| C. Replace the goldens by recorded harness outputs | One kind of recording; a harness run is slower than a unit test and fails less specifically |

### D2. Where the harness lives

| Option | Trade-off |
| --- | --- |
| **A. Statistics, runner and waiting windows in Kinetra; adapters and `kinetra_bench` in Lab** (recommended) | Follows *no mathematics in Lab* and the mechanism rule; needs Kinetra pull requests first and a new headless library |
| B. Statistics in Kinetra; runner in `labs/shared` (`kinetra_lab_testing`) | Fewer Kinetra changes; the runner would be the one mechanism outside Kinetra |
| C. Per-lab C++ runners writing `runs.csv`, statistics in a Python tool under `tools/bench/` | Quick to build, easy to plot; a second language for the statistics, outside the mathematics check and unusable by #248's search in C++ |

### D3. Interval method

| Option | Trade-off |
| --- | --- |
| **A. Paired bootstrap, stratified by scenario, percentile, seeded** (recommended) | No normality assumption, handles skewed and zero-heavy metrics, reproducible with a fixed seed; costs milliseconds per metric |
| B. Paired t-interval | Exact formula, no resampling; misleading for counts with many zeros and few seeds |
| C. Wilcoxon signed-rank with the Hodges-Lehmann estimate | Robust to outliers; estimates a median shift, harder to read as "products per hour" |

### D4. The verdict rule and its margins

| Option | Trade-off |
| --- | --- |
| **A. Lexicographic with a margin per tier (proposal: tier 1 none, throughput 1%, waiting 5%), 95% intervals** (recommended) | A small loss on a higher tier blocks a gain on a lower one only beyond its margin; margins are a judgement to set once |
| B. Strict: the first tier whose interval excludes zero decides | No margins to choose; a statistically clear 0.1% throughput loss blocks a halving of waiting |
| C. The harness reports, the user decides each time | No rule to get wrong; no automatic verdict for CI or #248's search |

### D5. Seeds, run length and warm-up

| Option | Trade-off |
| --- | --- |
| A. Today's standard: 10 seeds, 250 s, no warm-up | Known budget (95 s on four threads for 400 runs); intervals wide on small floors |
| **B. 30 seeds per scenario, 600 s, the first 60 s left out** (recommended) | About twice today's standard sweep per variant; throughput measured on a filled factory; set after a pilot measures the spread |
| C. Sequential: add seeds in blocks of ten until the verdict is decided or a cap is reached | Fewest runs for clear cases; the stopping rule needs care, and an experiment's run set depends on its outcome |

### D6. What proves no contacts in i4sim

| Option | Trade-off |
| --- | --- |
| **A. SAFETY STOP on; tier 1 counts every cut it makes, also those below `negligible_cut_mm_s`, with the negligible ones reported apart** (recommended) | Runs stay realistic (a cut prevents the contact and the run goes on), and it is exactly #245's assertion; tiny flush cuts may keep the count above zero for reasons that are not steering |
| B. SAFETY STOP off; tier 1 counts contacts | Measures the method directly; a contact changes the rest of the run, and contact resolution takes part |
| C. Both: every experiment runs each variant twice | The strongest evidence; twice the time |

### D7. The waiting window

| Option | Trade-off |
| --- | --- |
| **A. T = 0.1 s, 1 mm net displacement, tumbling windows** (recommended) | Measured in the prototype, keeps today's 10 mm/s; misses waits shorter than 0.1 s |
| B. T = 0.5 s, 5 mm | Steadier, fewer windows; misses short waits and blurs the inspector's current wait |
| C. T = 0.1 s, sliding windows (one per tick) | Finer timing; a ring buffer per agent and a count that is not a whole number of windows |

### D8. Replacing the speed-based waiting measure

| Option | Trade-off |
| --- | --- |
| A. Replace it everywhere in one pull request | One measure at once; recordings, columns and inspector rows change together |
| **B. Add the new measure beside it; remove the old after #244** (recommended) | Comparable with the history meanwhile; two waiting columns for a while |
| C. The new measure in the harness only; the inspector keeps the old | No recording changes; the inspector shows a different waiting from the one the objective counts |

### D9. Blueprint time caps in the harness

| Option | Trade-off |
| --- | --- |
| **A. The experiment's `seconds` overrides a blueprint's cap; the cap stays the session's** (recommended) | Every floor runs equally long, so `1680x960-` joins; a run is no longer how the blueprint's author meant the floor to end |
| B. Honor the cap and measure rates per hour | Faithful to the blueprint; a 50-second run is mostly warm-up |
| C. Leave capped floors out | Today's practice; one of six floors unmeasured |

### D10. Dotio's objective

| Option | Trade-off |
| --- | --- |
| **A. Validity, then pursuit success, then pursuit duration; maximized on Hard, held in a band on Easy and Medium** (recommended) | Keeps the difficulties apart; the bands need today's values as reference |
| B. Validity, then damage to the player per minute | One number a player feels; depends heavily on the scripted player's shooting |
| C. Validity only now; strength waits for #248's capture value | Nothing to tune against the script; #247's pursuit changes have no objective until then |

### D11. Demo's objective

| Option | Trade-off |
| --- | --- |
| **A. No deep overlap, then contact time, then legs per minute (formation error for Fleet and Swarm), then waiting** (recommended) | Puts touching first, as in i4sim, while allowing it; four tiers |
| B. No deep overlap, then legs per minute, then contact time | A faster crowd that touches more wins; fits Demo's "not collision-free" |
| C. Per scenario its own single metric | Each scenario says what it shows; no common ordering across scenarios |

### D12. Speed in the verdict

| Option | Trade-off |
| --- | --- |
| **A. Reported, never decisive; a speed pull request uses `--jobs 1` with baseline and candidate interleaved** (recommended) | The verdict stays deterministic on any machine; speed regressions show only when read |
| B. Speed as the last tier | Catches a slower algorithm automatically; timing on a shared machine is noisy and machine-bound |
| C. A separate performance mode with its own verdict | Clean separation; a second rule to maintain |

### D13. Which metamorphic relations are exact gates

| Option | Trade-off |
| --- | --- |
| **A. Power-of-two scaling bit for bit; rotation, translation and relabeling within a tolerance on short scenarios and in distribution on long runs; mirroring once the passing side is a parameter (#245)** (recommended) | Uses what floating point makes exact; scaling first needs a length scale for every constant |
| B. Every relation with a tolerance only | No constant has to scale exactly; hides an unscaled constant within the tolerance |
| C. Short scenarios only, no distributional checks | Fast and specific; long-run order effects stay unseen |

### D14. Several candidates and the worst seed

| Option | Trade-off |
| --- | --- |
| **A. Holm-corrected intervals for several candidates; the worst seed reported, not decisive** (recommended) | Honest when #248 compares many; robustness visible without a second rule |
| B. No correction; the worst seed as a tier after the mean | Simpler; with many candidates one wins by chance |
| C. Decide by the worst seed (minimax) from the start | #248's robustness rule now; one bad seed dominates every verdict |

### D15. The harness in CI

| Option | Trade-off |
| --- | --- |
| **A. Not in CI at first: a pull request pastes `report.md`, as the sweep's results are pasted now** (recommended) | No CI cost; relies on the author running it |
| B. An on-demand workflow (a label) that builds `main` and the branch and posts the report | Repeatable evidence on every optimization; a few minutes of runner time per request |
| C. On every pull request that touches a lab's logic | Never forgotten; slow CI for every refactor, where the goldens already decide |

## Affected areas

When the plan is carried out, not in this pull request:

- Kinetra: a statistics header, `ProgressWindows`, the `Kinetra::Experiment` library, their tests and contract pages.
- Lab: `tools/bench/` (`kinetra_bench`, `compare_with_main.sh`), an adapter in each lab's test helpers, the i4sim sweep files converted, the motion benchmark and Dotio's benchmark folded in, Lab's boundary table and verification table (new rows), [performance](../performance.md), each lab's test guide and README.
- Recordings: none until the step that replaces the waiting measure, if chosen.

This pull request adds this page only.

## Test plan

For the harness itself, when it is built:

| Goal | Check |
| --- | --- |
| The statistics are right | Contract tests against reference values computed outside Kinetra; zero variance, one pair and empty input |
| The harness finds no difference where none is | A/A: the standard experiment against itself, every interval zero-width at zero, verdict *equivalent* |
| The harness finds a known difference | `original` against `reciprocal`, and a variant without the departure check: *worse* on the measured tier |
| Results do not depend on threads | One experiment at `--jobs 1` and at the hardware threads: equal `runs.csv` but time columns |
| A move is a refactor | The i4sim adapter's standard experiment equals `standard.recording.csv` |
| Invariants catch a violation | A mutation per invariant, each caught with the run's replay command |
| The waiting measure holds at every step | `ProgressWindows`' tests at five steps; the convergence experiment |

Level of this pull request: Docs.

## Review

- **Seeds are not the world.** A significant difference over 30 seeds on six floors is a statement about those floors and that workload; the scenarios must cover the situations the optimization targets, or the verdict says nothing about them.
- **Chaos weakens pairing.** On long runs a small change soon gives an unrelated trajectory; the pairing then removes the floor's and the seed's share but no more. The correlation within pairs, in the report, shows it.
- **An objective gets optimized.** Dotio's objective scores enemies against a scripted player; #248's search will exploit the script's habits. The script's strategy should vary by seed before #248 searches against it.
- **Scaling may find many constants.** `simulation_constants.h` and Kinetra's tolerances are in absolute units; each that does not scale is a refactor before the exact relation holds. That is the point of the relation and #244's work, but it can take several pull requests.
- **Statistics in Kinetra.** A statistics header is new ground for an engine; it is justified by the mathematics rule and by #248, and it stays headless and dependency-free.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`; the pull request records the result.

## Open points

- The open decisions above, D1 to D15.
- The spread of the metrics over seeds is not measured yet; the seed count of D5 should follow from a pilot run of the standard experiment before step 6 sets its default.
- Mirroring needs the passing side as a parameter in i4sim and in Kinetra's avoidance; that belongs to #245.
- Dotio's cornered-enemy timing stays outside the harness; if #248 tunes the shelter search, it needs a scenario of its own.
