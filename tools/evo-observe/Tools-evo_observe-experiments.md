# Evo experiments as files

In Evo a child is about as hard-working as its parent, give or take a small random step. Suppose you want to know what happens without that step, when no family ever becomes lazier or more diligent than it was. You need the same world with and without it, on several seeds, and a fair way to compare. You describe that in a small file; a script plays it and writes down what it found.

## Table of contents

- [An example](#an-example)
- [The experiment file](#the-experiment-file)
- [Trying several values](#trying-several-values)
- [What is measured](#what-is-measured)
- [How to read a finding](#how-to-read-a-finding)
- [What it writes](#what-it-writes)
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

You may give several files at once. If two of them need the same runs, those are played only once.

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
- **`runs/<name>/`** holds each world's runs, as [the observing script](Tools-evo_observe#what-it-writes) leaves them, with a `setup.json` that says how they were made.

The options `--program`, `--jobs` and `--limit`, and the exit codes, are the same as those of the observing script.

## The v0.3.0 batch

The folder [examples/v0_3_0](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/evo_observe/examples/v0_3_0) holds the experiments behind the choices of version 0.3.0. They are a good model for a larger study: one file per question, all sharing two controls, the released world without and with hunters.

| Files | Question |
| --- | --- |
| `b1-mind*`, `b1s-*` | Do creatures with a memory do better than those that only react? |
| `b2-reward` | Does learning during life help, and how fast should it be? |
| `b3-body` | What changes when creatures move with a real body? |
| `b4-flow*` | What changes when energy flows through plants, grazers and hunters? |
| `b5-drift*` | What happens when bodies and temperaments drift? |
| `w6-*` | Do bodies, hunters and energy flow work together? |

```sh
tools/evo_observe/experiments.py --program "$PWD/build-release/kinetra_evo" --jobs 4 --output /tmp/batch \
    tools/evo_observe/examples/v0_3_0/*.json
```

The batch ran at commit `c0c4e76`. Later versions changed two defaults, how creatures move and what the schools teach, so only a build of that commit gives the same numbers. What came out is in [Evo's decisions](Evo-decisions).
