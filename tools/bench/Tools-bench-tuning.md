# Letting the experiment harness tune a variant

Some settings have no obviously right value. How strongly should an enemy be drawn toward the player: 0.8, or 1.2? Tuning lets the computer search. It tries many values, keeps the ones that do well, and tries again around those. At the end it checks the winner on rounds it has never seen.

## Table of contents

- [The tuning file](#the-tuning-file)
- [How the search works](#how-the-search-works)
- [The score is the worst seed](#the-score-is-the-worst-seed)
- [Constraints](#constraints)
- [Stopping in time](#stopping-in-time)
- [The final check](#the-final-check)
- [What it writes](#what-it-writes)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## The tuning file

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

This is the example the tests use ([tune-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/tests/tune-smoke.json)). It varies one number, how strongly Dotio's enemies are pulled toward the player, between 0.5 and 1.5. It looks for the best `pursuit_s` and allows at most 50 steps in which an enemy has no route. Start it with:

```sh
./build-release/kinetra_bench tune tools/bench/tests/tune-smoke.json --output /tmp/tune
```

| Property | Meaning | Default |
| --- | --- | --- |
| `experiment` | The [experiment](Tools-bench-run#the-experiment-file) to play, relative to this file | Required |
| `metric` | The measure to improve, as named in `comparison.csv` | Required |
| `parameters` | What may vary: a `name`, the `path` in the variant, `min` and `max` | Required |
| `baseline` | The variant to start from and to beat; not named `tuned` | The experiment's |
| `scenarios`, `seeds` | What the search plays | The experiment's |
| `validationSeeds` | Seeds kept apart for the final check | 101 to 130 |
| `constraints` | [Gates](Tools-bench-gates) a candidate must pass | None |
| `seed` | The seed of the search itself | |
| `generations`, `evaluations` | When to stop; give at least one | |
| `population` | Candidates per generation | 4 + ⌊3 ln n⌋ for n parameters |
| `initialStep` | The first step, as a share of each range | 0.3 |

A parameter may add `"scale": "log"`, so that doubling and halving weigh the same; `"integer": true`, for whole numbers; and `"start"`, where to begin. Without `start` it begins at the baseline's value, or in the middle of the range.

## How the search works

The method is called CMA-ES. It guesses a cloud of values, plays them all, and moves the cloud toward the ones that did best. It also learns the cloud's shape: if two settings only help together, it stretches in that direction. One such round is a *generation*. Kinetra holds the method, in [cma_es.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/experiment/cma_es.h).

Each candidate is the baseline's variant with the new values filled in. It plays every training scenario with every training seed, and the baseline plays them once, first. The same tuning file gives the same candidates on every platform.

A real tuning takes some hundreds of candidates. Run it by hand on a workstation, or [on GitHub](Tools-bench-run#running-it-on-github). The ordinary CI only runs the small example above.

## The score is the worst seed

A candidate is not scored by its average, but by its *worst* seed. For each scenario that worst value is divided by the baseline's average there, which makes scenarios comparable. The worst scenario then gives the score.

The reason is that an average hides damage. A setting could do splendidly in nine rounds and ruin the tenth. Judged by the worst seed, no round may get much worse to pay for a gain elsewhere.

If the baseline's average in a scenario is zero, there is nothing to divide by, and the scenario is *not scored*. It still counts for the constraints, and in the final check its worst seed may not get worse. Some measures are zero only because [nothing was measured](Tools-bench-gates#judging-each-scenario-by-itself). A candidate that measures nothing where the baseline did counts as failing, or the search would pick an enemy that never ends a chase for its short chases. Keep unscored scenarios in all the same: they guard against damage where the measure sees nothing. A tuning trained only on the scenes with contact once made another scene lose two thirds of its completed routes. A tuning in which no scenario can be scored is refused.

## Constraints

A constraint is a gate, judged for each candidate against the baseline. Breaking one of the lab's own rules, such as an overlap, counts as a failed constraint too. A candidate that fails one always ranks below every candidate that passes all of them, and the more it fails, the lower.

Watch the number of seeds. A gate that needs an interval needs ten pairs per scenario. With fewer training seeds it can never pass, and every candidate fails. Only `at_most` works with any number, because it looks at each run by itself.

A gain in one scenario can hide a loss in another. Give a constraint `"scenarios": "each"`, or a list of names, and every one of them must pass. Dotio's tunings do so for the length of a chase, for enemies in a wall and for enemies that stand still, so that neither of the two players on HARD pays for the other.

## Stopping in time

A tuning that is cut off halfway has not checked its winner. With `--budget SECONDS` it stops by itself: a new generation begins only if it and the final check still fit, at the slowest pace seen so far. Then the best candidate up to that point gets its final check. If not even one generation fits, the tuning is refused, with the time it would need.

After each generation it writes `tuning.csv` and `tuned.json`, so something is left when the machine stops. The *Bench* workflow gives every tuning a budget of 17,400 seconds, nearly five hours.

## The final check

The winner was chosen *because* it did well on the training seeds, so its result there is flattering. The harness therefore plays it once more against the baseline, on the seeds that were kept apart. It passes when three things hold:

- it passed every constraint during the search;
- its worst new seed beats the baseline's in every scored scenario, and is not worse in the others;
- the experiment's own [comparison](Tools-bench-compare) passes. If the tuning plays only some of its scenarios, the report names those that a gate could not judge. Dotio and Evo without gates have none, so there the worst seeds alone decide.

## What it writes

- **`report.md`** tells the story: the old and new values, why the search stopped, the worst seeds and the conclusion.
- **`tuned.json`** is the winning variant. It becomes part of a lab only when a pull request adopts it.
- **`tuning.csv`** has one line per candidate, the baseline first.
- **`validation.json`** and the folder `validation/` hold the final check as an ordinary experiment with its output, so each of its runs can be repeated.

The exit code is 0 when the tuned variant passes, 1 when it does not, 3 when only the comparison of the final check is inconclusive, and 2 when the input is wrong or a run failed. The same file and build always give the same outputs, whatever the number of threads.

Two limits to know. The command that repeats a run of the final check does not find an i4sim floor that was given as a relative path, because `validation.json` lies in another folder. And one generation must finish before the next begins, so with few runs per generation some threads stand idle.
