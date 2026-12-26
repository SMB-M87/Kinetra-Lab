# How the experiment harness reaches a verdict

Two variants never score exactly the same, so a difference alone says little. The harness asks a better question: is the difference larger than chance would give, and large enough to care about? This page explains the three ways to compare, how the verdict comes about, and how to read the report.

## Table of contents

- [Three ways to compare](#three-ways-to-compare)
- [Why the same seeds](#why-the-same-seeds)
- [The verdict rule](#the-verdict-rule)
- [Several measures, in order](#several-measures-in-order)
- [Pooling the scenarios](#pooling-the-scenarios)
- [The report](#the-report)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## Three ways to compare

**Two settings in one build.** Give the experiment a `baseline`. `run` then judges every other variant against it.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/original-reciprocal.json --output /tmp/known
```

**Two outputs you already have.** `compare` takes the baseline's directory and the candidate's, and pairs each variant with the same variant of the other output. Both must come from the same experiment text and hold the same runs; anything else is refused. The experiment's own `baseline` plays no part here.

```sh
./build-release/kinetra_bench compare /tmp/bench-main /tmp/bench-branch --output /tmp/compared
```

**Your branch against `main`.** This is the usual question before a merge, and one script answers it. It checks out `origin/main` beside your work, builds the harness in both, runs your version of the experiment file with each, and compares.

```sh
tools/bench/compare_with_main.sh labs/i4sim/experiments/standard.json
```

`--base REF` takes another commit than `main`; `--base HEAD` compares a commit with itself, which must come out equivalent. What follows `--` goes to `run`. The outputs land in `build-compare/`.

## Why the same seeds

Seed 7 may simply be a hard one: a crowded floor, an awkward start. If the baseline plays seed 7 and the candidate seed 8, that difference in luck lands in the result. So both play the same scenario with the same seed, and the harness looks at the *difference within each pair*. Most of the luck cancels out.

From those differences it computes a range that very likely holds the true difference, a *95 % interval*. It does so by *bootstrap*: draw from the measured differences again and again, 10,000 times, and see how far the average moves. A narrow range means the runs agree. The drawing has a fixed seed, so the same outputs always give the same report.

With fewer than ten pairs per scenario there is no interval at all. The harness then says *inconclusive* rather than pretend to know.

## The verdict rule

Each measure has a *margin*: how much change is too small to matter. The verdict depends on where the interval lies. Read it with the direction turned so that a positive number is worse.

| Verdict | When the interval |
| --- | --- |
| *Worse* | Lies wholly above zero and reaches past the margin |
| *Better* | Lies wholly past the margin on the good side |
| *Equivalent* | Lies wholly within the margin, on both sides |
| *Inconclusive* | Does anything else, such as straddle zero |

For example, with a margin of 1 %, a loss between 0.4 % and 1.8 % is *worse*. A gain between 0.4 % and 1.8 % is only *inconclusive*, because part of it lies inside the margin.

The rule is stricter for good news on purpose. A real loss should be caught as soon as it shows. A gain should be clearly larger than the noise we agreed to ignore, or every lucky change would count as an improvement.

Some measures have no margin, such as time in contact: any increase counts. Then *better* means wholly below zero, and *equivalent* is possible only when nothing changed at all.

## Several measures, in order

A lab cares about more than one thing. In i4sim, robots must not have to brake to avoid touching, *and* the factory must produce, *and* robots should not stand waiting. The lab therefore puts its measures in order; each is a *tier*. The list is the lab's *objective*.

The first tier that comes out *better* or *worse* decides. A tier that is *equivalent* or *inconclusive* passes the question to the next one. When no tier decides, the candidate is *inconclusive* if any tier was, and otherwise *equivalent*.

So a variant that produces more but brakes more often loses: safety comes first in the list. The tiers and margins are on each lab's page: [i4sim](I4sim-tests#experiments) and [Demo](Demo-tests-experiments#the-comparison). Dotio and Evo have none, so their experiments can only be judged [with gates](Tools-bench-gates). All other measures are *descriptive*: they are in the report and decide nothing. Speed in ticks per second is one of them, because it depends on the machine and on what else it is doing.

If an experiment has several candidates, the chance that one of them looks good by luck grows. The harness widens the intervals to make up for it (Holm's method), so that the chance of any wrong verdict together stays at 5 %.

## Pooling the scenarios

One verdict has to cover all scenarios, and each scenario counts equally. A rate, such as products per hour, is compared as a ratio, so that a busy floor does not outweigh a small one. A count that may be zero is compared as a plain difference.

Some rates do not exist in every scenario. Demo's Terrain gives nobody a route to complete, so "routes completed per minute" is always zero there. That scenario is left out for that measure, and the report names it. If only one side of a pair is zero, both get a small fixed addition first, so that a candidate that loses everything still shows as *worse* and is not dropped from the count.

## The report

`report.md` is written to be pasted into a pull request. It gives:

- the verdict per candidate, and which tier decided it;
- every tier, for all scenarios together and for each apart;
- counts that should be zero, with how large the true rate could still be when none were seen;
- the worst seed per scenario, with the command that repeats that run;
- the descriptive measures.

`comparison.csv` holds the same numbers for a program to read. It has one line per candidate, measure and scenario, and one for all scenarios together, marked `*`.

| Columns | Meaning |
| --- | --- |
| `candidate`, `baseline`, `metric`, `scenario`, `tier` | What is compared |
| `pairs`, `baseline_mean`, `candidate_mean` | How many pairs, and both averages |
| `statistic`, `estimate`, `low`, `high`, `confidence` | A `difference` or a `log_ratio`, with its interval |
| `relative_change`, `relative_low`, `relative_high` | The same as a share of the baseline |
| `effect_size`, `wins`, `ties`, `losses`, `correlation`, `p_value` | How large the difference is against its spread, in how many pairs the candidate won, and how alike the pairs were |
| `margin`, `verdict` | Filled for a tier or gate over all scenarios, and per scenario for a gate that [judges each by itself](Tools-bench-gates#judging-each-scenario-by-itself). `not judged` marks a scenario of such a gate that did not run |
| `worst_seed`, `worst_value`, `worst_replay` | Filled per scenario |

How the rule came to be, with the measurements that led to it, is in the [comparison history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-bench-comparison).
