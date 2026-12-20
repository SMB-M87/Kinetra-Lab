# Experiment harness

`kinetra_bench` runs an experiment: every variant × scenario × seed of one lab, headless, each run on its own on every hardware thread, and writes one line per run that a later run, on any machine, compares equal or not. It compares a candidate with a baseline on the same seeds, within one build or across two, with confidence intervals and a verdict by the lab's objective. It also tunes a variant's parameters by CMA-ES, choosing the best worst seed ([tuning](#tuning)).

It is the harness of the optimization track ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)); today it runs i4sim, Dotio and Demo, through the adapters in their test helpers, and replaces i4sim's sweep, whose files became [i4sim's experiments](I4sim-tests#experiments), and the statistics of Dotio's behavior benchmark, now [Dotio's experiments](Dotio-tests#experiments); [Demo's experiments](Demo-tests#experiments) are its first benchmark.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Use](#use)
- [The labs' adapters](#the-labs-adapters)
- [The comparison](#the-comparison)
  - [The verdict rule](#the-verdict-rule)
  - [Gates](#gates)
  - [The report](#the-report)
  - [Decisions](#decisions)
- [Metamorphic relations](#metamorphic-relations)
- [Tuning](#tuning)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[i4sim's experiments](I4sim-tests#experiments) · [Dotio's experiments](Dotio-tests#experiments) · [Demo's experiments](Demo-tests#experiments) · [Kinetra's runner](https://github.com/SMB-M87/Kinetra/wiki/Engine-experiment) · [Design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#the-statistical-harness)

## Purpose and scope

A refactor must keep every result, and an optimization must be judged on many seeds: both need the same runs, fast and repeatable. The runner and the statistics know no lab and live in Kinetra (`Kinetra::Experiment`); this tool reads the experiment file, asks the lab's adapter for each run, writes and compares the tables, and judges a candidate against a baseline by the lab's objective. A lab's adapter may also check invariants after every tick, as i4sim's does: a run that violates one fails. Demo's objective has its metrics type ([#377](https://github.com/SMB-M87/Kinetra-Lab/issues/377)); Dotio's objective in the comparison and Dotio's and Demo's invariants per tick are later steps of the [plan](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#plan-in-pull-requests).

## Concepts

| Term | Meaning |
| --- | --- |
| Experiment | A JSON file: `lab`, `seconds` (simulated per run, at each variant's own step), `scenarios`, `seeds` (a list, or a range `{"from": 1, "count": 30}`), `variants` (named JSON objects that the lab reads), and optionally `description`, `budgetSeconds`, `warmupSeconds` (simulated seconds at the start of each run that throughput and waiting leave out, D5; from 0 to less than `seconds`; Dotio and Demo refuse one), `baseline` and `gates` (a list of rules, each on another metric: [gates](#gates)). Unknown properties are errors |
| Scenario | What a run is played on: for i4sim a floor (a catalog name, `test-environment` or a path relative to the file), for Dotio a difficulty, for Demo a showcase or Terrain with an agent count |
| Variant | What is compared: for i4sim a `motion` object in the [scenario format](I4sim-blueprints#scenario-section-format), optionally with a `transform` that turns, moves or relabels the floor of each run (the [metamorphic relations](I4sim-tests#metamorphic-relations)), for Dotio an enemy tuning, for Demo the agents' avoidance model, passing, wander mode and tick rate (`ticksPerSecond`). i4sim also reads a `numerics` object, the switches of the numerical foundation ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)): one per behavior change of its plan, each off by default, so a step's change is judged against the step before in one build until the plan's last step turns them all on and records once (Demo's and i4sim's are on and gone since that step, so no switch is open, and an object with any property is refused). |
| Run | One variant, scenario and seed; every variant runs every scenario with every seed, which pairs the variants |
| Adapter | A lab's side: its scenarios, variants, one run, its columns, its event log and its summary |
| Recording | `recording.csv`: the compared columns of each run, the number of events in its log and an FNV-1a fingerprint of the log's bytes without carriage returns; small enough to commit |
| Baseline, candidate | The variant (or the output) compared with, and the one judged against it; a pair is one scenario and seed run by both, its difference candidate minus baseline |
| Invariant | A rule every state of a correct run keeps, checked by the lab's adapter after every tick (`violation()` of a result); a run that breaks one fails, whatever its metrics |
| Metric | A number per run that the lab reads from `runs.csv`, with a direction (lower or higher is better), a pooling over scenarios (log ratio for a positive rate, log ratio where defined for a rate that some scenarios lack, with its continuity for a zero on one side, difference for a count that can be zero) and, for counts that should be zero, the rule of three |
| Objective, tier | The lab's ordered list of tiers, each a metric and a margin, a fraction of the baseline; the other metrics are descriptive |
| Verdict | Per tier, from its interval pooled over the scenarios: *better*, *worse*, *equivalent* or *inconclusive*, and per candidate its first decisive tier ([the verdict rule](#the-verdict-rule)); under gates, the gates alone decide ([gates](#gates)) |
| Gate, finding | One of an experiment's `gates`: a metric that decides under a rule, `equivalent`, `not_worse`, `at_most` or `better` ([gates](#gates)); under gates, a decided difference on another tier is a finding, reported with its replay commands, never the verdict |

## Use

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor --events \
    --recorded labs/i4sim/experiments/standard.recording.csv
```

| Option | Effect |
| --- | --- |
| `--jobs N` | Threads, at least 1; by default the hardware's |
| `--output DIR` | Writes `runs.csv`, `run.json` and the lab's summaries (i4sim: `summary.csv`, `floors.csv`; Dotio and Demo: `statistics.csv`); with a `baseline`, `comparison.csv` and `report.md` |
| `--events` | With `--output`: each run's event log under `events/VARIANT/`, and `recording.csv` |
| `--compare DIR` | Every column of `runs.csv` but the times equal to an earlier output's, and with `--events` the logs byte for byte; an output from before the lab added columns compares in those it has, and the others are named |
| `--recorded FILE` | With `--events`: `recording.csv` equal to a committed recording, such as `standard.recording.csv`, in every column the recording has; columns the lab added since are named and not compared until it is recorded anew |
| `--log DIR` | Each run's log ([run log](Shared-diagnostics#run-log)) as JSON lines in `DIR`, under the run's event-file name with `.jsonl`, at `info`; for a lab whose adapter takes a log (i4sim: its events as `i4sim.events`), so a run with and without it shows what the log costs. Another lab refuses it |
| `--variant`, `--scenario`, `--seed` | Repeatable filters; a comparison then leaves out the runs not run |

The summary per variant, the wall time against `budgetSeconds`, each run that violated an invariant with its first violation and replay command, and, with a `baseline`, the report go to the standard output. Exit codes: 0 done, every candidate better or equivalent (under [gates](#gates), every gate passed: equivalent, [not worse](#gates) or [within the limit](#gates)); 1 a difference found by `--compare` or `--recorded`, or a candidate worse (under gates, also better on an equivalence gate); 3 a candidate inconclusive; 2 invalid input, a run that failed or a run that violated an invariant, reported after every table is written.

## The labs' adapters

A lab joins the harness through an adapter in its test helpers, which says what each part of an experiment means for that lab. Every lab fills the same rows; the lab's own page lists its values in full.

| Row | i4sim | Dotio | Demo |
| --- | --- | --- | --- |
| Scenario | A floor: a catalog name, `test-environment` or a path | A difficulty, optionally with a scripted player (`hard:mixed`), or the capture game (`capture-N`) | A showcase by its `--scenario` name, or `terrain-N` with N agents |
| Variant | A `motion` object, optionally a `transform` ([relations](#metamorphic-relations)) and the `numerics` and `geometry` switches | An enemy tuning: wander mode, `strength` and search, `paths` and `forces` | The agents' motion: avoidance model, passing, wander, `ticksPerSecond`, the `geometry`, `paths` and `motion` switches |
| Seed | The floor's workload and movers | The game, the scripted player and the enemies | Chaos's roaming points, Terrain's world and crowd, each agent's start offset; 0 is the authored scene |
| `seconds` | At the variant's own step, after `warmupSeconds` | At 60 updates per second | At the variant's ticks per second |
| `runs.csv` | The sweep's columns (`mode`, `blueprint`), then the metrics and invariant counts | The sums the statistics form rates from, the fingerprint and the paths' look | Overlaps, contacts, legs, waiting, the fingerprint and the paths' look |
| Summaries | `summary.csv` per variant, `floors.csv` per variant and floor | `statistics.csv` | `statistics.csv` |
| Event log | The run's plan, contact and stall events | `tick,slot,event,detail` | `tick,agent,event,detail` |
| Objective | Three tiers ([i4sim's comparison](I4sim-tests#experiments)) | None yet: compares only under `gates` | Four tiers ([Demo's comparison](Demo-tests#the-comparison)) |
| Full table | [i4sim's experiments](I4sim-tests#experiments) | [Dotio's experiments](Dotio-tests#experiments) | [Demo's experiments](Demo-tests#experiments) |

## The comparison

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/original-reciprocal.json --output /tmp/known
./build-release/kinetra_bench compare /tmp/bench-main /tmp/bench-branch --output /tmp/compared
tools/bench/compare_with_main.sh labs/i4sim/experiments/standard.json      # origin/main against this checkout
tools/bench/compare_with_main.sh labs/i4sim/experiments/smoke.json --base HEAD -- --jobs 1
```

- **Within one build.** An experiment with `baseline` compares every other variant with that one; `run` writes `comparison.csv` and `report.md` with the runs. Without `baseline` it compares nothing, as the standard experiment, the refactor's safety net, does.
- **Across two builds.** `compare BASELINE_DIR CANDIDATE_DIR [--output DIR]` pairs two outputs of `run`, each variant with the same variant of the other output, by scenario and seed. Both must hold the same runs of the same experiment, by the fingerprint of its text in `run.json`; the experiment's own `baseline` plays no part.
- **Against `main`.** `compare_with_main.sh EXPERIMENT [--base REF] [--output DIR] [-- RUN OPTIONS]` does it all: it checks out the base (`origin/main`, fetched) as a worktree in `build-compare/base`, builds `kinetra_bench` there and in this checkout with the `release` preset, runs this checkout's experiment file with both, and compares. The outputs go to `build-compare/<experiment>/`; `--base HEAD` compares a commit with itself.
- **Over time.** CI runs each lab's standard experiment after every push to `main` and keeps the results per commit; the Pages site charts them at [`/bench/`](https://smb-m87.github.io/Kinetra-Lab/bench/), with the range of commits where a result changed ([experiment history](Tools-bench-history)).

The known worse variant is Reciprocal against Original ([original-reciprocal.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/original-reciprocal.json)), decided on tier 1; Original at half its speed ([comparison-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/comparison-smoke.json)) is decided by throughput alone, in the end-to-end test. An A/A comparison is *equivalent* within and across builds. The measurements behind the rules below are in the [comparison history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-bench-comparison).

### The verdict rule

Every tier of every lab is judged alike, from its interval pooled over the scenarios, turned so that positive is worse:

| Verdict | When the interval |
| --- | --- |
| *Worse* | Lies wholly above zero and reaches past the margin |
| *Better* | Lies wholly past the margin on the better side, its upper end below −margin (without a margin: wholly below zero) |
| *Equivalent* | Lies wholly within ±margin |
| *Inconclusive* | Anything else, such as an interval that straddles zero |

- **Tiers decide in order.** A candidate's verdict is its first tier that is *better* or *worse*; an *equivalent* or *inconclusive* tier passes to the next. With none decisive it is *inconclusive* when a tier is, otherwise *equivalent*.
- **Why the asymmetry.** A real loss is caught as soon as it shows beyond zero, while a gain must show beyond the margin, so a change within the noise the margin allows wins nothing.
- **A rate some scenarios lack** pools by log ratio over the scenarios where it is defined, each weighing the same (`Pooling::log_ratio_where_defined`), and never falls back to a difference. A scenario where a run has the rate zero on both sides leaves the tier out, and the report names it. A pair with it zero on one side only takes the metric's continuity on both sides (Haldane's correction), so a total loss shows as *worse*. With no scenario left, the tier has no verdict and passes to the next.
- **Each lab's tiers** are on its page: [i4sim](I4sim-tests#experiments), [Demo](Demo-tests#the-comparison). Dotio has none yet.

### Gates

An experiment's `gates` name the tiers that decide, each by its metric, with a rule. Under gates only the gates decide, and only every gate passing passes. A gate may name a metric of the lab that is no tier: it is judged as a tier after the lab's own, numbered on.

| Rule | JSON | Passes when | Used by |
| --- | --- | --- | --- |
| `equivalent` (default) | `{"metric": "products_per_hour", "margin": 0.01}` | The verdict is *equivalent*; *better* fails as *worse* does | The [long metamorphic runs](#metamorphic-relations), the convergence checks |
| `not_worse` | `{"metric": "steering_contact_s", "rule": "not_worse", "floor": 0.05, "relative": 0.1}` | The interval's upper end stays below max(`floor`, `relative` × the pooled baseline mean); a smaller value never fails it | Tier 1 of i4sim's [convergence checks](I4sim-tests#convergence-checks) |
| `at_most` | `{"metric": "agent_contact_episodes", "rule": "at_most", "limit": 0}` | The metric is at most `limit` in every run of the candidate, whatever the interval | Demo's [guarantee](Demo-tests#the-guarantee), i4sim's guarantee check |
| `better` | `{"metric": "turning_per_unit", "rule": "better", "margin": 0.1}` | The verdict by the rule above is *better*; *not better* fails as *worse* does | Demo's and Dotio's `paths.json` |

- **Why each rule.** `equivalent` asks that a transform or a coarser step changes nothing. `not_worse` exists because without a margin an interval is *equivalent* only at [0, 0], so a profile that cuts at every step could never pass, and a step that cut less failed as *better*. `at_most` states a guarantee, a bound of every run that a pooled interval cannot show: one episode in one of 300 runs moves the mean too little to decide. `better` states an acceptance that asks for a gain.
- **The verdict under gates.** A `not_worse` gate is *worse* when its interval also lies wholly above zero, *inconclusive* otherwise. An `at_most` gate is *worse* when any run exceeds the limit. A `better` gate is *worse* when the rule finds it worse, *not better* otherwise. A candidate that passes every gate is *equivalent*, *every gate passes*.
- **Several gates.** A convergence check asks several things at once ([D1 of #244](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-numerical-foundation#d1-what-the-convergence-gate-asks)). The gates decide in their order: the first that is *better* or *worse* gives the verdict, else the first *inconclusive* one. The report's *Decided by* names that gate and every other that did not pass, and `run` prints each (`step-200 against step-1600: worse; gate steering_contact_s: worse; gate waiting_s_per_goal_h: better`).
- **Findings.** The tiers that are no gate are judged by the same rule and reported. One that is *better* or *worse* is a finding: listed in the report with its change, its interval and the candidate's worst seed per scenario and its replay command, and printed after the verdict (`half-turn against floor: equivalent; finding: better on tier 1 (steering_contact_s)`). A finding is never the verdict.
- **In the report.** The margin column reads `not worse: below max(0.05 per run, 10 % of the baseline)`, `at most 0 in every run` or `better beyond 10 %`; `comparison.csv`'s `margin` holds the bound or the limit. For an `at_most` metric whose goal is zero, the report lists the candidate's runs that show one, with the worst seed's replay command.
- **Refused before any run:** a gate that names no metric of the lab, or a metric twice; an unknown `rule`; `margin` under `not_worse` or `at_most`; `not_worse` without `floor` or `relative`, or with both zero; `floor` or `relative` on another rule; `at_most` without a `limit` of zero or more; a `limit` under another rule. Dotio, which has no tiers, compares only under gates. The single `gate` object of earlier files became the list ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)) and is refused with a pointer to it.
- **A gate that catches a broken guarantee** (#245, step 9). A gate that never fails proves nothing, so each lab's `guarantee-mutation.json` runs its guarantee beside two deliberate faults in it, which a variant's `"geometry": {"guaranteeMutation": ...}` turns on (`kinetra::GuaranteeMutation`, only with `guaranteedAvoidance`): `drop_hard_constraint`, the tightest hard constraint of each solve left out, and `minimax_relaxation`, the minimax relaxation over the hard and ORCA planes alike. The guarantee passes the contact gate and each mutation fails it, so the run exits 1: i4sim's [mutation check](I4sim-tests#mutation-check) and Demo's ([the guarantee](Demo-tests#the-guarantee)). CTest runs each lab's `guarantee-mutation-smoke.json` through [guarantee_mutation.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/guarantee_mutation.cmake) (`kinetra_bench_guarantee_mutation:<lab>`), a few seconds in Release; the thirty seeds run by hand.
- **The mutation check's time.** Per lab it is the smoke of its `guarantee-mutation.json`: a few seconds in Release; the full check, thirty seeds, runs by hand. On a runner i4sim's takes 23 s in CI's build, 165 s under the sanitizers and some 300 s with coverage counters, hence its test limit of 900 s (`CMakeLists.txt`). The mutation checks and the standard slices carry the label `gate` beside `unit`, so the `coverage` preset leaves them out (SMB-M87/Kinetra-Lab#1143, [what it counts](Tools-coverage#what-it-counts)); the build, the sanitizers and Windows still run them.
- Demo's contact gate stays two-sided: it already has a 20 % margin, so it can pass while both tick rates touch, and a coarser tick can step over a touch of one tick that a finer one counts, so fewer episodes there may be a symptom rather than a gain. Demo's convergence experiment gates contact by `contact_episodes`, since its contact is mostly touches of one tick ([Demo's convergence](Demo-tests#convergence)). Lab's `paths.json` of Demo and Dotio run today's paths on both sides until each lab's smoothing step gives the candidate its switch, so their two gates toward a gain fail on `main` by design.

### The report

`report.md` is written for a pull request's *Verification* (D15): the verdict per candidate and the tier that decided, each tier pooled over the scenarios, the tiers per scenario, the counts that should be zero with the rule-of-three bound, the candidate's worst seed per scenario in the deciding metric with its replay command, and the descriptive metrics. `comparison.csv` has one line per candidate, metric and scenario, and one pooled over the scenarios (scenario `*`):

| Columns | Meaning |
| --- | --- |
| `candidate`, `baseline`, `metric`, `scenario`, `tier` | What is compared; `tier` only on the pooled line of a tier |
| `pairs`, `baseline_mean`, `candidate_mean` | Pooled, the mean over scenarios of each scenario's mean, of the scenarios the pooled line holds (one pooled by log ratio where defined leaves out those without the rate) |
| `statistic`, `estimate`, `low`, `high`, `confidence` | The mean difference (`difference`) or mean log ratio (`log_ratio`) and its bootstrap interval; empty below ten pairs per scenario |
| `relative_change`, `relative_low`, `relative_high` | The same as a fraction of the baseline |
| `effect_size`, `wins`, `ties`, `losses`, `correlation`, `p_value` | `d_z`; pairs in which the candidate is better, equal or worse by the metric's direction; the correlation within pairs, which says what the pairing removed; the bootstrap p-value of no difference |
| `margin`, `verdict` | On a tier's pooled line: its margin in the units of its interval, and its verdict |
| `worst_seed`, `worst_value`, `worst_replay` | Per scenario: the candidate's seed with the worst value, and the command that repeats it |

### Decisions

Each rule above was settled with the user; the reruns that showed its effect are in the [comparison history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-bench-comparison).

| Date | Decision | Effect |
| --- | --- | --- |
| 2026-12-03 | *Worse* only on an interval wholly above zero and past the margin; one that straddles zero is *inconclusive*, and the next tier decides | Departure-check's cuts, [−3.4 %, +5.8 %], went from *worse* to *inconclusive* |
| 2026-12-03 | *Better* only on an interval wholly past the negative margin | Departure-check's waiting, −2.9 % [−5.8, −0.02] at a 5 % margin, went from *better* to *inconclusive* |
| 2026-12-03 | i4sim's tier 1 leaves out SAFETY STOP's negligible cuts, at most 2 mm/s (departing from D6's *every cut*) | Most cuts were a mover flush with a neighbor; they stay descriptive |
| 2026-12-03 | A rate some scenarios lack pools by log ratio where defined, with the continuity for a zero on one side | Demo's legs per minute: Terrain left out, small scenarios no longer hidden |
| 2026-12-03 | A long metamorphic run holds when throughput is *equivalent* within 1 %; cuts and waiting are reported | [Long runs](#metamorphic-relations) |
| 2026-12-03 | The comparison's acceptance (step 6 of #243) met | Reciprocal against Original *worse* on tier 1; A/A *equivalent* |
| 2026-12-03 | Dotio and Demo keep only the short metamorphic tests | [Open points](#open-points) |
| 2026-12-04 | i4sim's tier 1 counts mover- and pair-seconds, no longer ticks | No verdict changed within one step; across steps only seconds compare |
| 2026-12-04 | A convergence check's tier 1 gate is `not_worse` | [Gates](#gates) |
| 2026-12-04 | The score of a tuning is the best worst seed (D10 of #248) | [Tuning](#tuning) |

## Metamorphic relations

A metamorphic relation transforms a world and states what the run must then give, without knowing the right answer ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests); #243, steps 10 and 11). Each lab tests the same kinds of relation in its own `metamorphic_tests.cpp`, short and fast; only i4sim also runs them long, in the harness.

| Relation | What it does | Exact? |
| --- | --- | --- |
| Turn | Quarter, half and three-quarter turns; a turn by quarters only swaps and negates coordinates, which floating point does exactly | Within a small distance of the turned path; it keeps handedness, so a passing side stays the same |
| Move | By whole units of the lab's world (i4sim's cells, Demo's chunks, Dotio's 16-cell steps) and far out; each lab simulates relative to a local origin ([#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)) | Bit for bit, as long as the world's floats hold the layout exactly |
| Reorder | The agents or movers in another order (reverse, or shuffled from the seed) | Within a small distance |
| Power-of-two scaling | Every length and speed of the simulation, and the scene, times 2^k (a `length_scale`) | Bit for bit ([D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)); the rounding guards are derived from the magnitudes they compare (#244, D7) |

- **A relation that fails** is a `finding:` case, marked `should_fail`: a known way in which a scene depends on its orientation or order, such as Demo's legacy doorway or Dotio's path wanderer. A finding is reported, never hidden.
- **Long runs** (i4sim). A variant may carry a `transform` object beside its motion settings: `rotate` (0, 90, 180 or 270), `translate` (`{"x": mm, "y": mm}`) and `relabel` (`"reverse"`, or `"shuffle"` from the run's seed). [metamorphic.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic.json) and [metamorphic-quarter.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic-quarter.json) compare these against the floor itself.
- **The gate of long runs.** A relation on long runs holds when throughput is *equivalent* within 1 %: `"gates": [{"metric": "products_per_hour", "margin": 0.01}]`. Cuts and waiting are heavy-tailed over seeds and at 30 seeds decide nothing, so they are reported, and a difference there is a finding with its replay, not the verdict ([gates](#gates)).
- **Why only i4sim runs long.** Dotio's streamed world is generated per absolute cell, so it neither turns nor moves with a transform, and a game fills its pool's slots in its own order. Demo's adapter would have to rebuild a showcase's script from its stops.

What each lab's relations hold, with its figures: [i4sim](I4sim-tests#metamorphic-relations), [Demo](Demo-tests#metamorphic-relations), [Dotio](Dotio-tests#metamorphic-relations).

## Tuning

`tune` searches a variant's parameters by CMA-ES against an experiment, choosing the candidate with the best worst seed, and validates the best on held-out seeds ([#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248), [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-game-theory-tuning#tuning-by-search)). A tuning runs by hand on a workstation, some hundreds of evaluations; CI runs only its smoke.

```sh
./build-release/kinetra_bench tune tools/bench/tests/tune-smoke.json --output /tmp/tune
```

A tuning file names what to tune, against what, by which measure and for how long:

```json
{
  "experiment": "../../../labs/dotio/experiments/smoke.json",
  "baseline": "steering",
  "scenarios": ["hard"],
  "validationSeeds": [101, 102],
  "parameters": [{"name": "pursue", "path": "/forces/pursue", "min": 0.5, "max": 1.5}],
  "metric": "pursuit_s",
  "constraints": [{"metric": "routeless_ticks", "rule": "at_most", "limit": 50}],
  "seed": 1,
  "generations": 2
}
```

| Property | Meaning |
| --- | --- |
| `experiment` | The experiment file, relative to the tuning file: its lab, seconds, variants and gates; required |
| `baseline` | The variant every candidate starts from and is measured against; by default the experiment's `baseline`. It may not be called `tuned` |
| `scenarios`, `seeds` | The scenarios and the **training seeds**; by default the experiment's |
| `validationSeeds` | The **held-out seeds** of the validation, none a training seed; by default 101 to 130 |
| `parameters` | Each `{"name", "path", "min", "max"}`: `path` a JSON pointer into the baseline's variant object, whose missing objects are made; optionally `"scale": "log"` (a positive range, each factor weighing the same), `"integer": true` (rounded, written as a whole number) and `"start"`, the first mean; without it the baseline's value at `path`, or the middle of the range |
| `metric` | The tuned metric, by its name in `comparison.csv`, with the lab's direction; required |
| `constraints` | Gates, as an experiment's `gates` |
| `seed`, `generations`, `evaluations` | CMA-ES's seed, and its budget: at least one of the two limits |
| `population`, `initialStep` | Candidates per generation (by default 4 + ⌊3 ln n⌋) and the first step size in units of a range (0.3) |

**The search.** Kinetra's `kinetra::CmaEs` ([cma_es.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/experiment/cma_es.h)) works in the unit cube; each parameter maps its coordinate to its range, linear or by Kinetra's portable logarithm, so a seed gives the same candidates on every platform. Each generation, every candidate is a copy of the baseline's variant object with its parameters set, and runs every training scenario and seed on the runner's threads, without event logs; its metrics are read as `run` writes them to `runs.csv`. The baseline runs once, first.

**The score: the best worst seed** (D10 of #248, settled with the user on 2026-12-04). A candidate's score is, per scenario, its worst training seed in the tuned metric as a share of the baseline's mean there, and the worst of these over the scenarios: no seed may get much worse for a gain elsewhere, and the share makes scenarios comparable. A scenario whose baseline mean is zero has no share and is **not scored**: it stays out of the score, its runs still judge the constraints, and in the validation its worst seed may not get worse. So a lab's scenarios without the tuned metric, such as Demo's showcases without contact, guard the constraints during the search (#248, step 12: Demo's first tuning, trained on the showcases with contact alone, lost two thirds of Circle's legs). A tuning in which every scenario's baseline mean is zero is refused.

**Constraints.** Each constraint is judged as a gate of the candidate against the baseline on the training seeds ([the comparison](#the-comparison)), each candidate on its own, at 95 %, so its verdict does not depend on its generation's size; a run that violates one of the lab's invariants fails the constraint `invariants`. CMA-ES is told the score oriented so that lower is better, plus 10⁷ per failed constraint, so a candidate that fails one ranks after every candidate that passes them all, and by the number it fails. A gate judged on an interval needs ten pairs per scenario, so with fewer training seeds it is *inconclusive* and fails; `at_most` judges every run and works with any number. The best candidate of the whole search is the one with the lowest value told, the earliest on ties.

**The validation.** `tune` writes `validation.json`, the experiment on the tuning's scenarios and held-out seeds with two variants, the baseline and `tuned`, the baseline as `baseline` and the experiment's gates, and runs it by `run` into `validation/`, so its replay commands repeat any held-out run. The tuned variant passes when it passed every constraint in training, its worst held-out seed beats the baseline's in every scored scenario and is not worse in the others, and the comparison passes (the experiment's gates, or the lab's tiers; Dotio without gates compares nothing, so the worst seeds alone decide).

| Output | Contents |
| --- | --- |
| `tuning.csv` | A line per evaluated candidate, the baseline first (generation 0): `generation`, `candidate`, the parameters, `score`, the worst scenario's `worst_scenario`, `worst_seed` and `worst_value`, `failed_constraints` (separated by `;`) and `ranking`, what CMA-ES was told; numbers in their shortest exact form, so a seed gives the same file |
| `tuned.json` | The best candidate's variant object, for a lab's experiments as variant `tuned` until a pull request adopts it (D11) |
| `validation.json`, `validation/` | The validation's experiment and its `run` output, with `report.md` and `comparison.csv` when the lab compares |
| `report.md` | The tuning: its parameters with the baseline's and the tuned values, the search and why it stopped, the best candidate's score and worst training seeds, the worst held-out seeds of both sides and the conclusion |

Exit codes: 0 the tuned variant passes; 1 it does not; 3 only the validation's comparison is inconclusive; 2 invalid input, a run that failed or a held-out run that violated an invariant. Every output but the times in `validation/run.json` is the same for the same tuning file and build, whatever `--jobs`.

## Structure

| File | Contents |
| --- | --- |
| [experiment_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/experiment_file.h) | Reading an experiment file into Kinetra's matrix and the variants' JSON text |
| [tables.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/tables.h) | `runs.csv` and `recording.csv`: headers, comparison, fingerprints, event logs |
| [comparison.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/comparison.h) | The pairing of runs, the statistics per metric and scenario, the verdict, `comparison.csv` and `report.md` |
| [run_record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/run_record.h) | `run.json`: the experiment's file, fingerprint and text, the commits, the build, the threads and the times |
| [tuning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/tuning.h) | The tuning file, a parameter's scale, the candidates' variants, the score by the best worst seed, the rank under constraints, `tuning.csv` and the tuning's `report.md`; the fields it shares with an experiment file are read by [experiment_fields.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/src/experiment_fields.h) |
| [main.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/src/main.cpp) | The command line, the dispatch on `lab`, `run` over any adapter, `compare`, and `tune`'s search and validation |
| [tune-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/tune-smoke.json) | The smoke tuning: Dotio's pursue force over two generations of the smoke experiment |
| [guarantee_mutation.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/guarantee_mutation.cmake) | The mutation check of a lab's guarantee gate: the guarantee passes it, each mutation fails it ([at most](#gates)) |
| [build_info.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/build_info.cmake) | Writes the commits of Lab and Kinetra into a generated header at every build, for `run.json` |
| [compare_with_main.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/compare_with_main.sh) | The comparison with `origin/main`, or another base |
| [history/](Tools-bench-history) | The experiment history: CI's run of the standard experiments per push to `main`, the data branch `bench-data` and its charts at `/bench/` on the Pages site |
| [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/include/i4sim/testing/bench_adapter.h) | i4sim's adapter and its metrics and objective (`BenchMetrics`), target `kinetra_i4sim_bench_adapter` in i4sim's test helpers |
| [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/include/dotio/testing/bench_adapter.h) | Dotio's adapter and its descriptive metrics (`BenchMetrics`), target `kinetra_dotio_bench_adapter` in Dotio's test helpers |
| [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/include/demo/testing/bench_adapter.h) | Demo's adapter and its metrics and objective (`BenchMetrics`), target `kinetra_demo_bench_adapter` in Demo's test helpers |

## How it works

```mermaid
flowchart LR
    F[experiment.json] --> R[bench: read the file]
    R --> A[lab adapter: floors, variants]
    R --> M[kinetra::experiment_runs: matrix order]
    M --> P[kinetra::run_experiment: N threads]
    A --> P
    P --> T[runs.csv, run.json, summaries, events, recording.csv]
    T --> C[equal to an earlier output or a recording]
    T --> V[lab metrics: values per run]
    O[runs.csv and run.json of another build] --> V
    V --> S[pairs by scenario and seed: Kinetra's statistics]
    S --> J[verdict by the objective: comparison.csv, report.md]
```

*Takeaway:* the order of the runs and of the results is the matrix's (variant, scenario, seed), whatever thread finished first, so equal experiments give equal tables but for the times; and the comparison reads only `runs.csv`, so a run and a comparison of two outputs judge alike.

The file is read and the adapter built before any run, so a fault stops the tool at once. Each run writes its own event log from the thread that ran it and does not keep it; the main thread writes the tables after every run has ended. A run that throws stops the others at their next run, and its error is reported after every thread has stopped.

**The comparison.** The lab's metrics read each line of `runs.csv` (i4sim's at the variant's step, which the experiment's text gives), and the runs pair by scenario and seed. Per metric and scenario, Kinetra's `summarize_pairs` gives the means, `d_z`, the wins and the correlation, and a bootstrap of the differences (10,000 resamples, seed 5489, at least ten pairs) the interval and p-value. Pooled over the scenarios, `stratified_bootstrap` resamples within each scenario, every scenario weighing the same: by log ratio when every value is positive and the metric is a rate, by difference otherwise; a rate pooled by log ratio where defined leaves out each scenario in which a pair has it zero on both sides, and adds the metric's continuity to both sides of a pair that has it zero on one side only ([rule](#the-verdict-rule)). Each tier's pooled intervals are taken at the confidence that Holm's step-down (`holm_levels`) gives each candidate among them, at a family-wise 5 %; with one candidate that is 95 %. The interval is turned so that positive is worse, relative for a log ratio and in the metric's units for a difference, with the margin as a share of the pooled baseline mean, and judged (`judge`, which takes *equivalent* from `kinetra::equivalent`). A run is deterministic, so the same outputs give the same report to the digit, but for a log ratio's last bit, which a C library may round otherwise.

## Invariants and contracts

- A run shares no state with another: its result does not depend on `--jobs`.
- `runs.csv` holds the lab's compared columns, the key first (variant, scenario, seed), then `elapsed_ms`, `ticks_per_second` and `replay`, the command that repeats the run alone. i4sim's keep the names of the sweep they replaced (`mode`, `blueprint`), so its recording compared equal across the move, and add its new metrics after them.
- A recording, or an earlier `runs.csv`, compares by column name in the columns it has: the key and some of the lab's columns, in their order. So a lab adds columns at the end without recording anew, and a refactor still compares every recorded column; `run` names the columns it did not compare. A recording with a column the lab no longer has, or without the key, is refused.
- A run that violates an invariant fails: `run` names it with its first violation and replay command after writing every table, and exits with 2.
- A recording is the same on every machine and operating system, Dotio's too since its scripted player takes Kinetra's `sin` and `cos` ([why](Dotio-tests#experiments)); a refactor keeps it, a deliberate behavior change records it anew in a commit of its own.
- `compare` judges only outputs of the same experiment text, by fingerprint, with the same runs; anything else is refused.
- A tier is *worse* only on an interval wholly on the worse side, and *better* only on one wholly past the negative margin; one that straddles zero, or reaches into the margin on the better side without lying within it, is *inconclusive* and passes to the next tier ([rule](#the-verdict-rule)).
- A rate pooled by log ratio where defined never falls back to a difference: each scenario it holds weighs the same, those without the rate are left out and named, and a pair with it zero on one side only takes the continuity on both sides, never a difference.
- Under gates only the gates decide, and only every gate passing passes: *equivalent*, under `not_worse` *not worse*, which a smaller value never fails, or under `at_most` *within the limit* in every run; a decided difference on another tier is reported as a finding, never as the verdict.
- Too few pairs give no interval, never a narrow one: such a tier is *inconclusive*. An A/A comparison (a variant against an equal copy, or one build against itself) gives every difference zero and every interval [0, 0], so every tier is *equivalent*.
- Ticks per second are reported, never decisive (D12): they depend on the machine and its load.

## Changing this module

| Change | Where | Check |
| --- | --- | --- |
| A new lab | An adapter in its test helpers with `Result` (with `ticks` and `seconds`), `columns`, `run`, `write_values`, `event_file` and `report`, its `lab` name in `run_command()` and its target in `kinetra_bench`'s link; for invariants, `violation()` of a result, which `run` then checks; for the comparison, a metrics type like i4sim's `BenchMetrics` (`metrics`, `objective`, `values()` of a `runs.csv` line, and for a rate pooled by log ratio where defined Demo's `continuity()`) passed to `run_with()` and dispatched in `compare_command()`. A lab without one runs as before and compares nothing | The adapter's own tests; an experiment file run twice compares equal; an A/A comparison is equivalent |
| A metric or tier of a lab | Its metrics type; a tier's margin is the user's decision (D4) | The metrics' test at two steps; a change in the metric changes the verdict of the case that pins it |
| The verdict rule or the statistics | `judge()` and `compare()` here; the statistics in Kinetra | `kinetra_bench:*` pins each outcome on made-up runs whose answer is known |
| A field of the experiment file | `experiment_file.cpp`, its documentation here, and each lab's files | `kinetra_bench_tests`; every bundled experiment loads |
| A column of a lab | The lab's adapter, after its other columns; a recording compares without it until it is recorded anew, which needs the user's approval for i4sim's | The recording changes in that column only |

## Tests

`kinetra_bench_tests` (`kinetra_bench:*`) checks the experiment file and its faults, the warm-up and the gates among them, with the rules `not_worse`, `at_most` and `better` and each of their faults, that every bundled i4sim experiment loads, the metamorphic ones carry their gate and the convergence ones D1's three, tier 1 *not worse*, from 400 steps per second, and the reports at 200 none, and that the standard recording lists its runs in the runner's order, and the comparison and recording of tables, also of earlier tables without the newer columns; [comparison_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/comparison_tests.cpp) checks the verdict rule at its bounds (*better* only past the negative margin, with departure-check's waiting *inconclusive*), A/A (zero differences, *equivalent*), a candidate worse or better on throughput alone, a higher tier deciding before a lower one and a change within the margin passing to the next, Holm's confidence for two candidates, too few pairs, a rate with a zero pooled by difference, a rate pooled by log ratio where defined (a loss in Maze alone *worse* where the fallback to a difference finds it *equivalent*, Terrain left out, A/A *equivalent*, one seed of Maze without legs *worse* through the continuity where a 1 % loss alone is *equivalent*, a missing continuity refused, and a tier with no scenario left that passes to the next and leaves a gate *inconclusive*), the worst seed, the gate (it names a tier, alone decides, fails on *better*, and turns another tier's difference into a finding in the report), a gate on a metric that is no tier (judged as tier 4), several gates (A/A passes every one, tier 1 without a margin among them; the first gate not *equivalent* decides, an *inconclusive* one before a later one; the report names every gate that failed), the absolute gate `at_most` (no cut in any run passes, one cut in one run fails, a limit of one lets it pass, and a margin or floor under it, or a limit under another rule, is refused), the one-sided gate `not_worse` (A/A passes; fewer cuts, even none, pass where an equivalence gate without a margin fails them as *better*; just above the floor fails and just below passes; the floor against 10 % of the baseline takes the larger, either way round; on a rate pooled by log ratio the bound is relative; a configuration without a bound, or a floor on an equivalence tier, is refused), the pairing and its faults, `comparison.csv`, `report.md`, the rule of three and `run.json`. `kinetra_bench_end_to_end` runs [smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/smoke.json) twice with event logs and compares the two by output and by recording, repeats one run by its replay command, and checks that a changed recording, an unknown variant, `--jobs 0` and an unknown command are refused; then it compares the two outputs with `compare` (zero differences), runs [comparison-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/comparison-smoke.json) (Original's copy *equivalent*, Original at half the speed *worse* on throughput) and [convergence-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-smoke.json) (an A/A under the convergence gates, with an empty `numerics` object on one side, passes every gate, tier 1 *not worse*), and checks that `compare` refuses an output without `run.json` and two different experiments. Last it runs [violation.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/violation.json), whose two movers start touching: the run fails with exit code 2, names the overlap at tick 1 and its replay command, writes its counts to `runs.csv`, and the replay fails alike. `compare_with_main.sh` builds a second tree and is run by hand. [tuning_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/tuning_tests.cpp) checks the tuning file and its faults (held-out seeds that are training seeds among them), a parameter's linear, logarithmic and whole scale, the training and validation experiments, a candidate's variant object, the score by the worst seed per scenario in either direction, a scenario whose baseline mean is zero left unscored and its worst held-out seed not worse, that a candidate failing a constraint ranks after every one that passes and by the number it fails, `tuning.csv` and the report's conclusion; `kinetra_bench_tune_smoke` ([tune_smoke.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/tune_smoke.cmake)) runs [tune-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/tune-smoke.json) twice, on two threads and on one, and requires the same `tuning.csv`, `tuned.json`, `validation.json` and `report.md`, every candidate that fails its constraint ranked after every one that passes (the smoke's constraint bites, so it has both), and the validation in the report; then it refuses a tuning file with a metric the lab lacks. The adapters' tests are `kinetra_i4sim_bench_adapter` ([i4sim's tests](I4sim-tests#suites)), `kinetra_dotio_bench_adapter`, beside `kinetra_dotio_bench_smoke`, which runs Dotio's smoke experiment twice ([Dotio's tests](Dotio-tests#suites)), and `kinetra_demo_bench_adapter`, beside `kinetra_demo_bench_smoke`, which also runs Demo's [comparison-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/experiments/comparison-smoke.json) and compares two outputs of it, and its [convergence-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/experiments/convergence-smoke.json), an A/A at 240 ticks per second under the convergence gates ([Demo's tests](Demo-tests)); Demo's also read its metrics from a line of `runs.csv` and compare a variant with itself and legacy steering with reciprocal avoidance through Kinetra's paired statistics. `kinetra_dotio_bench_smoke` checks that `compare` refuses Dotio's outputs. `kinetra_bench_guarantee_mutation:i4sim` and `:demo` run each lab's guarantee-mutation smoke and require the guarantee to pass the contact gate and each mutation to fail it, with exit code 1; `kinetra_bench_tests` and Demo's adapter tests check that the mutation files carry the gates of `guarantee.json`.

```sh
cmake --build --preset dev --target kinetra_bench kinetra_bench_tests kinetra_i4sim_bench_adapter_tests \
    kinetra_dotio_bench_adapter_tests kinetra_demo_bench_adapter_tests
ctest --preset dev -R '^kinetra_(bench|i4sim_bench_adapter|(dotio|demo)_bench_adapter:|(dotio|demo)_bench_smoke$)'
```

## Open points

- The metamorphic relations run long only for i4sim ([metamorphic.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic.json)): Dotio's streamed world neither turns nor moves, and Demo's adapter does not transform a showcase; the user settled on 2026-12-03 that Dotio and Demo keep only the short metamorphic tests.

- Dotio has metrics but no objective: its `BenchMetrics` are all descriptive, so an experiment of Dotio's compares only under `gates`, as [paths.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/experiments/paths.json) does; one with a `baseline` and no gates runs but compares nothing, and `compare` refuses its outputs, until D10's tiers, which hold Easy and Medium in a band, have a rule.
- No `--no-invariants`: every run checks its lab's invariants, at about a tenth of its time.
- The design's `summary.csv` per variant, scenario and metric is not written: i4sim's adapter writes its own `summary.csv` per variant. The comparison has the candidate's worst seed per scenario.
- `compare_with_main.sh` needs a base with `run.json`, so `origin/main` serves as a base once this comparison has merged.
- `tune`'s `validation.json` lies in the output directory, so the replay command of a held-out i4sim run on a floor given as a path relative to the experiment file does not find it; the validation itself reads it from the experiment's directory.
- `tune` evaluates a generation's candidates and then the next; with fewer runs per generation than hardware threads, threads idle. The lab tunings of #248 (steps 11 to 13) run tens of runs per candidate.
