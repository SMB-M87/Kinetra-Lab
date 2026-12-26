# Gates: what must hold in an experiment

The normal verdict asks whether a candidate is better. Sometimes that is the wrong question. Turning a factory floor by 90 degrees should change nothing, so "better" would be as suspicious as "worse". And a promise such as "robots never touch" is broken by one touch in three hundred runs. For such questions an experiment names *gates*: the exact things that must hold.

## Table of contents

- [What a gate does](#what-a-gate-does)
- [The four rules](#the-four-rules)
- [Which rule to choose](#which-rule-to-choose)
- [Judging each scenario by itself](#judging-each-scenario-by-itself)
- [Several gates and findings](#several-gates-and-findings)
- [What is refused](#what-is-refused)
- [Checking that a gate can fail](#checking-that-a-gate-can-fail)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## What a gate does

A gate picks one measure of the lab and says what must be true of it. As soon as an experiment has gates, only they decide, and all of them must pass. The lab's usual [order of measures](Tools-bench-compare#several-measures-in-order) still appears in the report, but no longer gives the verdict.

This experiment passes when throughput stays the same within one percent:

```json
"baseline": "floor",
"gates": [{"metric": "products_per_hour", "margin": 0.01}]
```

A gate may name any measure of the lab, also one that the usual verdict ignores.

## The four rules

| Rule | Passes when | Extra fields |
| --- | --- | --- |
| `equivalent` (the default) | The difference is certainly smaller than the margin, in both directions | `margin` |
| `not_worse` | The loss is certainly smaller than a bound; a gain never fails it | `floor`, `relative` |
| `at_most` | No single run of the candidate exceeds the limit | `limit` |
| `better` | The gain is certainly larger than the margin | `margin` |

"Certainly" means that the whole [interval](Tools-bench-compare#why-the-same-seeds) lies on the right side.

The bound of `not_worse` is the larger of two: `floor`, a fixed amount, and `relative`, a share of the baseline's average. For instance `{"metric": "steering_contact_s", "rule": "not_worse", "floor": 0.05, "relative": 0.1}` accepts an increase below 0.05 seconds per run, or below 10 % of the baseline if that is more.

## Which rule to choose

- **Something must change nothing.** Take `equivalent`. The long [metamorphic runs](Tools-bench-relations) do.
- **Something may only improve or stay.** Take `not_worse`. It exists because of measures without a margin, such as time in contact. There `equivalent` passes only when nothing changed at all, and a candidate with *less* contact would fail for being better.
- **A guarantee must hold in every run.** Take `at_most` with a limit of zero. An average cannot show this: one touch in one of 300 runs hardly moves it.
- **A change was made for a gain, and must prove it.** Take `better`. Demo and Dotio use it for smoother paths, in their `paths.json`: a smoothed route must turn less than the plain one.

Demo's check of its own time step uses `equivalent` for contact, not `not_worse`. A coarse step can jump over a touch that lasts one fine step, so *fewer* touches there may be a fault and not a gain.

## Judging each scenario by itself

A gate normally looks at all scenarios together, so a gain in one can hide a loss in another. Motion values for Demo once passed "trips not worse than 1 %" while the scene Circle lost a sixth of its trips. With `scenarios` a gate judges each one apart, and passes only when every one passes:

```json
{"metric": "pursuit_s", "rule": "not_worse", "relative": 0.05, "scenarios": "each"}
```

Instead of `"each"` you may give a list of names. One gate of each kind may stand on the same measure: one for all scenarios together and one per scenario. `at_most` takes no `scenarios`, since it already holds in every run.

**When a scenario did not run.** If you [filter a run](Tools-bench-run#running-it), such a gate judges only what was played. The terminal and the report then name the rest: `not judged: hard (did not run)`. The verdict and the exit code count only what ran, so a filtered run that passes is not the whole experiment passing. A gate over all scenarios together does not give this warning.

**When everything is zero.** No contacts at all is the best result there is. No finished chases means that nothing was measured. So each lab says for each measure what its zero means:

- *Zero means none*, as for contacts. Zero on both sides passes `not_worse` and `equivalent`, never `better`.
- *Zero may mean not measured*, as for the length of a chase. Zero on both sides leaves that scenario out, and the report names it. If nothing is left, the gate is *inconclusive*. So it is when only one side is zero and less would be better: a candidate that never ends a chase must not win with the shortest chases.

## Several gates and findings

An experiment often asks several things at once. The gates are read in their order. The first one that comes out *better* or *worse* gives the verdict, otherwise the first *inconclusive* one. The report names that gate and every other that did not pass, and the terminal prints each:

```text
step-200 against step-1600: worse; gate steering_contact_s: worse; gate waiting_s_per_goal_h: better
```

A gate can fail in two ways. `not_worse` is *worse* when the loss is certain, and *inconclusive* when the runs cannot rule it out. `at_most` is *worse* as soon as one run exceeds the limit. `better` is *worse* or *not better*. In each case the experiment does not pass.

A measure that is no gate but clearly moved is a *finding*. The report lists it with its interval, the worst seed and the command that repeats it. A finding never changes the verdict. It is there so that a surprise is seen:

```text
half-turn against floor: equivalent; finding: better on tier 1 (steering_contact_s)
```

## What is refused

A wrong gate stops the harness before the first run, so an hour of computing is never spent on a typing mistake. Refused are:

- a measure the lab does not have, or the same one twice in the same kind of gate;
- a rule that does not exist;
- a field that belongs to another rule, such as `margin` under `at_most`;
- `not_worse` without `floor` and `relative`, or with both at zero;
- `at_most` without a `limit` of zero or more, or with `scenarios`;
- a name in `scenarios` that the experiment does not play;
- the old single `gate` object; the list `gates` took its place, and the message says so.

Dotio and Evo have no usual verdict, so their experiments compare only when they have gates. With a `baseline` and no gates such an experiment runs, but compares nothing, and `compare` refuses its outputs.

## Checking that a gate can fail

A gate that never fails proves nothing. It might be measuring the wrong thing. So the gates that guard the promise of the guaranteed avoidance, that bodies stay apart, are tested with the promise broken on purpose.

Each of i4sim and Demo has a `guarantee-mutation.json`. It runs the lab's guaranteed avoidance beside two deliberate faults in it, switched on by `guaranteeMutation` in the variant:

- **`drop_hard_constraint`** forgets the most urgent rule each time a body picks its speed.
- **`minimax_relaxation`** lets all rules bend equally when they cannot all be kept, instead of holding the hard ones.

The correct version must pass every gate that guards the promise, and each fault must fail the one that measures it most directly. In i4sim that is the time in contact, `steering_contact_s`. In Demo it is `clearance_shortfall`: how far the gap between two agents falls short of the room they promise each other. A fault can eat into that room long before anybody touches, so a gate on contacts alone can miss it. Demo keeps its contact gate beside it.

Either way the experiment as a whole ends with exit code 1, and that is the result you want.

The full check takes thirty seeds and is run by hand. CTest runs a short form of it, `kinetra_bench_guarantee_mutation:<lab>`. That takes a few seconds in a release build and minutes under the sanitizers, which is why its time limit is 900 seconds. These tests carry the label `gate`, so that the [coverage](Tools-coverage#what-it-counts) run can leave them out. What the guarantee itself is, is on the labs' pages: [i4sim](I4sim-tests-checks#guarantee-check) and [Demo](Demo-tests-checks#the-guarantee).
