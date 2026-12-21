# Observing Evo on many seeds

`observe_seeds.py` runs [Evo](Evo) without a window on many seeds at once, each [observed](Evo-reference#observed-runs) with `--observe`, and sums up how each tribe fared ([issue 634](https://github.com/SMB-M87/Kinetra-Lab/issues/634)). A run on many seeds is how a claim about Evo is measured ([Evo's own rules](Work-agent-guide#evos-own-rules)); this script does the bookkeeping.

[Evo](Evo) · [Evo's reference](Evo-reference#observed-runs) · [Experiment harness](Tools-bench) · [Documentation index](Home)

## Table of contents

- [Use](#use)
- [What it writes](#what-it-writes)
- [How it works](#how-it-works)
- [Experiments as files](#experiments-as-files)
  - [The experiment file](#the-experiment-file)
  - [What it measures](#what-it-measures)
  - [What it writes](#what-it-writes-1)
- [The pace of one line](#the-pace-of-one-line)
  - [The night of one line](#the-night-of-one-line)
- [The river and its fords](#the-river-and-its-fords)
- [Tests](#tests)

## Use

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-8 --seconds 7200 --output /tmp/observed
tools/evo_observe/observe_seeds.py --seeds 1-4 --seconds 600 --output /tmp/maze -- --habitat maze
```

Each seed runs `kinetra_evo --seed N --seconds S --report S --observe OUTPUT/seed-N` followed by the world's options: by default `--graduates --habitat open --settle`, the world of the release founded anew on that seed. Options after `--` replace them.

| Option | Effect | Default |
| --- | --- | --- |
| `--program FILE` | The `kinetra_evo` to run | `build-release/kinetra_evo` |
| `--seeds LIST` | Seeds, as `1-8` or `1,3,9-10` | `1-8` |
| `--seconds N` | Simulated seconds per run | 7200 |
| `--jobs N` | Runs at once, each on its own thread | every core |
| `--limit S` | Wall seconds a run may take before it is stopped | 3600 |
| `--output DIR` | Where the runs and the summary go | required |

## What it writes

| File | Holds |
| --- | --- |
| `seed-N/` | The observed run (`run.json`, `tribes.jsonl`, `camps.jsonl`, `events.jsonl`, `lineage.jsonl`) and its census as `census.txt` |
| `runs.jsonl` | A line per seed: `seed`, `status` (`done`, `failed` or `timeout`), `wall_seconds`, `returncode` |
| `summary.jsonl` | A line per seed and grazer tribe: `living` and `seconds` at the last observation, `peak`, `gone_at` (the first observation from which nobody of the tribe lived again, or null), `max_generation`, the `crafts` anybody of it knew, the sums of `births`, `starved`, `aged` and `caught`, and from its last line `eaten`, `fires` and the living's mean genes (`size`, `size_spread`, `elongation`, `boldness`, `curiosity`, `sociability`, `time_constant`, `mutation_chance`, `mutation_strength`) where the run wrote them |
| `flows.jsonl` | Only for runs of `--ecology flow`, which write a `ledger.jsonl` ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)): a line per seed with the `light` the plants took, what the grazers (`eaten`) and hunters (`caught`) took in, summed over the run, and the trophic efficiency of each level over the run, `efficiency_grazers` (eaten over light) and `efficiency_hunters` (caught over eaten), null where the level below took in nothing |
| `summary.md` | The same as a table, and per tribe the seeds on which it lived to the end and its mean living there, and under flow a table of the flows per seed; printed as well |

Exit codes: 0 every run done; 1 a run failed or ran out of time, after the rest are summed up; 2 invalid input or no program.

## How it works

The script starts one `kinetra_evo` per seed from a pool of `--jobs` threads and waits for each within `--limit`. A run is deterministic, so a failed run is not tried again: its `census.txt` says why. The summary reads only `tribes.jsonl`; whatever else a study asks of the runs it reads from the files of each seed. Evo's program itself stays on one thread per world.

## Experiments as files

`experiments.py` runs experiments described in small JSON files and distills them into findings: per measured quantity the mean over seeds, a 95% confidence interval and an effect size against a control ([issue 649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)). A matrix of experiments is a list of files, and every finding names the file that reproduces it.

```sh
tools/evo_observe/experiments.py --output /tmp/findings tools/evo_observe/examples/no-drift.json
tools/evo_observe/experiments.py --output /tmp/sweep --jobs 4 tools/evo_observe/examples/sweep.json
```

It takes `--program`, `--jobs`, `--limit` and `--output` as `observe_seeds.py` does, and one or more experiment files. The runs of all files share one pool, and two files that describe the same run (world, seeds and seconds) run it once, since a run is deterministic.

### The experiment file

| Key | Holds | Default |
| --- | --- | --- |
| `name` | The experiment's name in the findings and the name of its run directory | The file's name without `.json` |
| `world` | `kinetra_evo`'s world options, a list of strings | The release's world, `--graduates --habitat open --settle` |
| `seeds` | Seeds, as `1-8` or `1,3,9-10` | `1-8` |
| `seconds` | Simulated seconds per run | 7200 |
| `control` | Optional: another experiment file, relative to this one, or an object with a `world` (and a `name`). The control lends only its world: it runs on this experiment's seeds and seconds | None: means and intervals only |
| `sweep` | Optional, instead of `control`: `{"measure": QUANTITY, "settings": {OPTION: [VALUE, ...]}}` | None |

```json
{"name": "no-drift", "world": ["--graduates", "--habitat", "open", "--settle", "--drift", "0"],
 "seeds": "1-8", "seconds": 7200, "control": "release.json"}
```

A **sweep** is its own control: the `world` is the base, and each value of each setting is a variant that differs from the base in that one option. A text value sets `OPTION VALUE` (replacing the base's value), `true` adds the bare option and `false` removes it with its value. The variants are ranked by how far they move `measure` (default `grazers`): by the absolute Hedges' g, where a difference without any spread in either group counts as the farthest; ties keep the file's order. [examples/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples) holds the release's world, a control pair, a small sweep and the settling run's mines (`settling-mines.json`, [issue 806](https://github.com/SMB-M87/Kinetra-Lab/issues/806)).

### What it measures

From each finished seed's `summary.jsonl` (a seed that failed or ran out of time is left out, and `n` says how many counted):

| Quantity | Means |
| --- | --- |
| `tribes_alive` | Grazer tribes with anybody living at the last observation |
| `grazers` | Grazers living at the last observation, all tribes |
| `crafts` | Crafts known in any tribe: the rung of the ladder reached |
| `starved`, `aged`, `caught` | Grazers dead of hunger, of age and by hunters over the run |
| `eaten`, `fires` | Food the grazers ate while the run was observed, and fires burning at the last observation, all tribes |
| `size`, `boldness`, `curiosity`, `sociability`, `time_constant`, `mutation_strength` | The living grazers' mean gene at the last observation, each tribe weighed by its living; a seed with nobody living has none |
| `size_spread` | The largest standard deviation of size within one tribe at the last observation: whether sizes split |
| `efficiency_grazers`, `efficiency_hunters` | Only for runs of `--ecology flow`: each level's trophic efficiency over the run, from `flows.jsonl`; a seed of pieces, or whose level below took in nothing, has none |

Per quantity: the **mean** over seeds; its **95% confidence interval** from Student's t with n − 1 degrees of freedom (none from a single seed); against the control, the **difference** of the means and **Hedges' g**, Cohen's d with the pooled standard deviation times 1 − 3 / (4 (n₁ + n₂) − 9), positive when the experiment's mean is higher. g is empty when neither group varies (the difference then says all there is) or when there are fewer than three seeds in all. Only the standard library is used: the t quantile comes from the exact finite sums of Student's t's distribution for whole degrees of freedom (Abramowitz and Stegun 26.7.3 and 26.7.4) and bisection.

### What it writes

| File | Holds |
| --- | --- |
| `runs/NAME/` | Per distinct run: what `observe_seeds.py` writes (`seed-N/`, `runs.jsonl`, `summary.jsonl`, `summary.md`), and `setup.json` with its world, seeds and seconds |
| `findings.jsonl` | A line per experiment (sweep variant) and quantity: `experiment`, `setting` (a sweep's variant, `base` for its base, else null), `quantity`, `n`, `mean`, `ci_low`, `ci_high`, `control`, and with a control `control_n`, `control_mean`, `control_ci_low`, `control_ci_high`, `difference`, `hedges_g`, and in a sweep the `rank` within its quantity |
| `findings.md` | The same as a table per experiment, and per sweep its ranking by `measure`; printed as well |

Exit codes as `observe_seeds.py`: 0 every run done, 1 a run failed or ran out of time (the rest are distilled), 2 invalid input or no program.

`distill.py` holds the statistics and reads only finished files, so a study can import it to distill an output again.

## The pace of one line

`pace.py` reads the seeds `observe_seeds.py` wrote for a world founded by one grazer (`--one-founder`) and prints, per seed, the simulated second and the generation at which the line reached each step of Evo's ladder that today's world has ([redesign](Evo-redesign#first-buildable-step), [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945)), the grazers living at minutes 1, 4 and 10, and how the run ended; then per step on how many seeds it came, with the median and range of its second and generation, and how many seeds saw FIRE before the first night (`--night`, 240 s) and HUT within `--deadline` (600 s). It runs nothing and uses the standard library only.

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/pace -- --graduates --settle --one-founder
tools/evo_observe/pace.py /tmp/pace
```

| Step | The first sign of it |
| --- | --- |
| CHILD | The first grazer born (`lineage.jsonl`) |
| CAMP | The first `camp_founded` of the chronicle (`events.jsonl`) |
| FIRE | The first `fire_lit`: a fire that burns, not only one found |
| HUT, FIELD | The first `built` of `building` and of `farming` |

The generation is the line's front at that tick: the highest generation born by then. The chronicle does not name the creature that found a craft, so the finder's own generation may be lower. The line has died out when every grazer that lived, was born or walked in has died.

### The night of one line

`night.py` reads the same seeds, whose world of one founder has the night (or run with `--night unsheltered`) ([issue 1048](https://github.com/SMB-M87/Kinetra-Lab/issues/1048)), and prints per seed when FIRE and HUT came and, per night that fell in the run, whether a fire burned at nightfall, the grazers living at nightfall, those the hunters caught that night and those living at dawn; then on how many seeds FIRE came before the first night and HUT by 600 s, which lines died out and when, and per night the share of the grazers that lived that night, its births counted, that the hunters caught, for the seeds with and without a fire at nightfall. The nights come from `run.json` (`night`, `day_seconds`, `night_seconds`); a hunter that leaves at dawn (`"cause": "left"`) leaves the line's count alone. It runs nothing and uses the standard library only ([findings](Evo-findings-night#night-and-day-for-one-line)).

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/night -- --graduates --settle --one-founder
tools/evo_observe/night.py /tmp/night
```

## The river and its fords

`ford.py` reads the seeds `observe_seeds.py` wrote on the river map (`--habitat river --one-founder --settle`) and their `trips.jsonl` ([observed runs](Evo-reference#observed-runs), [issue 1119](https://github.com/SMB-M87/Kinetra-Lab/issues/1119)): one line per trip of a grazer from its camp, or its birth, to the first stone it picked up on the far bank. It measures whether a later generation walks to the ford more directly than an early one, the claim of the [redesign](Evo-redesign)'s THEN AND NOW.

```sh
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river -- --graduates --settle --one-founder --habitat river
tools/evo_observe/ford.py /tmp/river                 # --least 3 trips a generation, --factor 1.5
```

A trip's directness is its `shortest` walk through a ford divided by the length it `walked`, at most 1; its seconds are its ticks times the run's `tick_seconds`. Per seed, "then" is the earliest generation with at least `--least` trips and "now" the latest; each is the median directness, the median seconds and the share of trips through the narrow ford. A seed has learned the ford when then and now are different generations, now's directness is at least `--factor` times then's, and more than half of now's trips take the narrow ford. It prints a table per seed (trips, then, now, learned), the medians over the seeds with two generations, how many seeds learned, and the trips of grazers who knew ACROSS against those who did not. Run it once more on a run with `--no-across` for the control ([findings](Evo-findings-river#the-river-and-its-fords)). Standard library only; it reads, it runs nothing.

## Tests

`kinetra_evo_observe_seeds` (Linux, Python 3) runs the scripts against a stand-in for `kinetra_evo` written by the test: the command each seed gets, the summary of a tribe that dies out and of one that lives, a run that fails and one that hangs, and refused input; an experiment against its control file, a sweep and its ranking, shared runs that run once, a failed seed left out, and refused experiment files. The statistics are checked on small inputs worked out by hand: the t quantiles of a printed table, a mean with its interval, Hedges' g, and a sweep's ranking. The pace of one line is checked on a run written by hand: each step's second and front generation, a line that dies out, and the minutes counted. `test_ford.py` checks `ford.py`: then and now as the earliest and latest generation with enough trips, a seed with one generation or none, directness within 1, the trips split by ACROSS, the factor's and the narrow share's boundaries, the median rather than the mean, and an empty output.

```sh
python3 -B -m unittest discover -s tools/evo_observe/tests -v
```
