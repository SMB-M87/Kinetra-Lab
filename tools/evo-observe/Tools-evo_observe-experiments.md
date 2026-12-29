# Evo experiments as files

In Evo a child is about as hard-working as its parent, give or take a small random step. Suppose you want to know what happens without that step, when no family ever becomes lazier or more diligent than it was. You need the same world with and without it, on several seeds, and a fair way to compare. You describe that in a small file; a script plays it and writes down what it found.

## Table of contents

- [An example](#an-example)
- [The experiment file](#the-experiment-file)
- [Trying several values](#trying-several-values)
- [What is measured](#what-is-measured)
- [How to read a finding](#how-to-read-a-finding)
- [What it writes](#what-it-writes)
- [Sharing a batch between machines](#sharing-a-batch-between-machines)
- [The ground and the seasons](#the-ground-and-the-seasons)
- [Carcasses and growth](#carcasses-and-growth)
- [Roads and stores](#roads-and-stores)
- [The v0.3.0 batch](#the-v030-batch)

[Observing Evo on many seeds](Tools-evo_observe) · [Documentation index](Home)

## An example

```json
{"name": "no-drift",
 "world": ["--graduates", "--habitat", "open", "--settle", "--drift", "0"],
 "seeds": "1-8", "seconds": 7200, "control": "release.json"}
```

```sh
tools/evo_observe/experiments.py --output /tmp/findings tools/evo_observe/examples/no-drift.json
```

The option `--drift 0` takes the random step away. Evo runs this world on eight seeds, two simulated hours each. Then it does the same for the *control*, the world to compare with, here the released one. The script writes for every measure the average of both, how sure that average is, and how large the difference is.

You may give several files at once, or a folder of them. If two files need the same runs, those are played only once. Two experiments of the same name are refused, because the findings tell them apart by name.

## The experiment file

| Key | Holds | Default |
| --- | --- | --- |
| `name` | The name in the findings | The file's name |
| `world` | Evo's options, as a list | `--graduates --habitat open --settle` |
| `seeds` | Such as `1-8` or `1,3,9-10` | `1-8` |
| `seconds` | Simulated seconds per run | 7200 |
| `control` | Another file, relative to this one, or an object with a `world` | None |
| `sweep` | Several values to try, instead of a `control` | None |

Only the *world* of a control is used. It plays with the seeds and the seconds of the experiment itself, so that both sides differ in one thing only. Without a control you get averages and no comparison.

## Trying several values

A *sweep* tries a range of settings and ranks them by effect. The `world` is the starting point, and each value makes one variant that differs from it in that one option:

```json
{"world": ["--graduates", "--habitat", "open", "--settle"],
 "sweep": {"measure": "grazers", "settings": {"--drift": ["0"]}}}
```

A text or a number sets the option to that value. `true` adds an option that takes none, and `false` removes it. The variants are ranked by how far they move the `measure`, in either direction; by default that is the number of living grazers.

The folder [examples](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples) has a control, a sweep and more to copy from.

## What is measured

All measures come from the grazers, the creatures that build and settle:

| Measure | Means |
| --- | --- |
| `tribes_alive`, `grazers` | Tribes with anyone left, and creatures alive, at the last observation |
| `crafts` | How many crafts any tribe knows |
| `starved`, `aged`, `caught` | Deaths by hunger, age and hunters over the run |
| `eaten`, `fires` | Food eaten over the run, and fires burning at the end |
| `size`, `boldness`, `curiosity`, `sociability`, `time_constant`, `mutation_strength` | The average gene of those alive at the end |
| `size_spread` | How much sizes differ within one tribe: do big and small split apart? |

With `--ecology flow` there are two more, `efficiency_grazers` and `efficiency_hunters`: how much of the energy of the level below reaches this one.

A world with [a ground that wears or with seasons](Evo-ground) has up to four more, in percent of ordinary except the last:

| Measure | Means |
| --- | --- |
| `soil_grazers`, `soil_camps` | The richness of the ground under the grazers and under the camps |
| `season_grazers` | The season where the tribes live |
| `barren` | Food that did not grow because the ground was poor, over the run |

The first three are means over the whole run. Each tribe counts equally in every minute, and no longer once it has died out. So a world that loses its tribes early tells mostly of its good time.

A seed that failed or took too long is left out. The column `n` says how many counted.

## How to read a finding

- **The mean** is the average over the seeds.
- **The 95 % interval** (`ci_low` to `ci_high`) says how much to trust it. Eight seeds are few, and another eight would give another average, very likely within this range. One seed gives no interval.
- **Hedges' g** says how large a difference is, compared with how much seeds differ among themselves. If tribes vary by twenty creatures from seed to seed, a difference of two means little; if they vary by one, it means much. A positive g means that the experiment is higher than its control.

g stays empty when it has no meaning: when nothing varies on either side, or with fewer than three seeds in all. Then look at the difference itself. In a sweep, a difference without any variation counts as the largest.

The formulas are in [distill.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/evo_observe/distill.py). It reads only finished files, so you can also use it to work out an old result again.

## What it writes

- **`findings.md`** is the table to read, and is printed too; for a sweep it ends with the ranking.
- **`findings.jsonl`** has the same for a program, one line per experiment and measure.
- **`runs/<name>/`** holds each world's runs, as [the observing script](Tools-evo_observe#what-it-writes) leaves them, also with the `setup.json` that says how they were made.

A large world whose file does not mention `--carcasses` is played without them, although the program itself switches them on for one founder. A control thus stays the control it was, and `setup.json` names the choice.

The options `--program`, `--jobs` and `--limit`, and the exit codes, are the same as those of the observing script. `--seconds` replaces the length of every file, for a quick try.

## Sharing a batch between machines

A large batch takes an hour on one computer. `--part 2/8` plays only the second of eight parts: of each world every eighth seed, from the second on. When all parts are done, put their outputs side by side in one folder and bring them together with the same files:

```sh
tools/evo_observe/experiments.py --part 2/8 --output /tmp/parts/2 tools/evo_observe/examples/v0_3_0
tools/evo_observe/experiments.py --gather /tmp/parts --output /tmp/batch tools/evo_observe/examples/v0_3_0
```

`--gather` plays nothing and writes what one machine would have written. A seed that no part has is reported as missing, and so are the seeds of a world that a part did not finish because it was interrupted. A single part may also be the folder itself. You may use the same `--output` again: what it holds of these worlds is replaced. It cannot be one of the parts. The workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) does all this for you.

## The ground and the seasons

The folder [examples/layers](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples/layers) asks what [worn ground and seasons](Evo-ground) do. It has two files for the open world and two for each start of the large world. `maze.json` is a sweep: from a world with `--ground watch`, it tries the ground on and the seasons on. `maze-both.json` sets both together against the same control.

```sh
tools/evo_observe/experiments.py --jobs 4 --output /tmp/layers tools/evo_observe/examples/layers/*.json
```

That is 160 different runs of 40 simulated minutes, some three minutes on four cores in a Release build. The control wears its ground without anyone feeling it, so its soil says what a family would have done to the ground. Eight seeds show a direction here and no verdict; [what came out](Evo-findings#worn-ground-and-seasons) took 48 more from each start.

## Carcasses and growth

The folder [examples/carcasses](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples/carcasses) asks what [carcasses and growing children](Evo-carcasses-and-growth) do. It has four files for the open world and four for each start of the large world. `maze.json` is a sweep that tries carcasses and growth apart, and `maze-both.json` sets both together against the same control. `maze-ground.json` and `maze-ground-both.json` do the same with `--ground on`.

```sh
tools/evo_observe/experiments.py --jobs 4 --output /tmp/carcasses tools/evo_observe/examples/carcasses/*.json
```

That is 320 different runs of 40 simulated minutes. [What came out](Evo-findings-carcasses) took 64 seeds from each start.

## Roads and stores

The folder [examples/roads](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples/roads) asks what [roads and stores](Evo-roads-and-stores) do, on 60 seeds of 30 simulated minutes. `regions.json` and `meadow.json` are sweeps that try each apart, in the large world and in the meadow, against a control with `--roads watch`. `regions-both.json` and `meadow-both.json` set both together against the same control.

```sh
tools/evo_observe/experiments.py --jobs 4 --output /tmp/roads tools/evo_observe/examples/roads/*.json
```

A run of the meadow takes about ten times as long as one of the large world. The table has no measure for roads themselves; read those in each run's [`roads.jsonl`](Evo-reference-observed-layers#the-roads). [What came out](Evo-findings-roads) was judged on other seeds.

## The v0.3.0 batch

The folder [examples/v0_3_0](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples/v0_3_0) holds the experiments behind the choices of version 0.3.0. They are a good model for a larger study: one file per question, most of them sharing two controls, the released world without and with hunters. The two about bodies need controls that glide, because the released world has bodies itself.

| Files | Question |
| --- | --- |
| `b1-mind*`, `b1s-*` | Do creatures with a memory do better than those that only react? |
| `b2-reward` | Does learning during life help, and how fast should it be? |
| `b3-body` | What changes when creatures move with a real body? |
| `b4-flow*` | What changes when energy flows through plants, grazers and hunters? |
| `b5-drift*` | What happens when bodies and temperaments drift? |
| `w6-*` | Do bodies, hunters and energy flow work together? |
| `line-*` | How far does one family come from each start of the large world, with carcasses and without? |

```sh
tools/evo_observe/experiments.py --program "$PWD/build-release/kinetra_evo" --jobs 4 --output /tmp/batch \
    tools/evo_observe/examples/v0_3_0
```

The figures in [Evo's findings](Evo-findings-options) come from commit `caf593828`; a later version that changes a rule gives others. `w6-body-flow` and `w6-body-flow-h` play the same worlds as `b4-flow` and `b4-flow-h`, because bodies are the default.
