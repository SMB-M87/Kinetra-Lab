# Observing Evo on many seeds

In Evo, small creatures live, learn and settle. How a world turns out depends on its random start: on one seed a tribe builds a village, on the next it starves. So a claim such as "fire helps" means something only when it holds on many seeds. These scripts play Evo many times without a window and sum up what happened.

## Table of contents

- [Which script for which question](#which-script-for-which-question)
- [Use](#use)
- [What it writes](#what-it-writes)
- [How it works](#how-it-works)
- [Experiments as files](#experiments-as-files)
- [The pace of one line](#the-pace-of-one-line)
- [The river and its fords](#the-river-and-its-fords)
- [Tests](#tests)

[Evo](Evo) · [Evo's options and files](Evo-reference-observed) · [Experiment harness](Tools-bench) · [Documentation index](Home)

Subpages: [Evo experiments as files](Tools-evo_observe-experiments) · [Three studies of one family](Tools-evo_observe-studies)

## Which script for which question

| You want to know | Use |
| --- | --- |
| How do the tribes fare in this world? | `observe_seeds.py`, on this page |
| Does this setting make a difference? | `experiments.py`, with [a file per experiment](Tools-evo_observe-experiments) |
| What do worn ground and seasons do? | `experiments.py`, with [the files for both](Tools-evo_observe-experiments#the-ground-and-the-seasons) |
| How fast does one family get on? | [`pace.py`](Tools-evo_observe-studies#how-fast-does-the-family-get-on) |
| Does it survive the night? | [`night.py`](Tools-evo_observe-studies#does-it-survive-the-night) |
| Which tribe lasts, or how far does a family come? | [`fates.py`](Tools-evo_observe-studies#which-tribe-lasts-and-how-far-does-a-family-come) |
| Do later generations know the way? | [`ford.py`](Tools-evo_observe-studies#do-later-generations-know-the-way) |

The first is the base of all others: they start it, or read what it wrote.

A question about a rule, answered by many short runs, or "did anything change?", is for the [experiment harness](Evo-tests-experiments#the-harness-or-the-scripts) that all labs share.

## Use

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-8 --seconds 7200 --output /tmp/observed
```

This plays the released world on eight seeds, two simulated hours each, on all cores. For another world, put Evo's own options after `--`. They *replace* the default ones, `--graduates --habitat open --settle`, so name everything you need:

```sh
tools/evo_observe/observe_seeds.py --seeds 1-4 --seconds 600 --output /tmp/maze -- --habitat maze
```

| Option | Effect | Default |
| --- | --- | --- |
| `--program FILE` | The Evo to run | `build-release/kinetra_evo` |
| `--seeds LIST` | Such as `1-8` or `1,3,9-10` | `1-8` |
| `--seconds N` | Simulated seconds per run | 7200 |
| `--jobs N` | Runs at the same time | Every core |
| `--limit S` | Real seconds a run may take before it is stopped | 3600 |
| `--output DIR` | Where everything goes | Required |

The exit code is 0 when every run finished, 1 when one failed or took too long, and 2 when the input is wrong or Evo is not built. Also with code 1, `summary.md` is written, with [what a stopped run left](#how-it-works) beside the runs that did finish.

You may use the same `--output` again. A seed's earlier recordings are removed before it runs, so nothing of an old run ends up in the new sums.

## What it writes

Start with `summary.md`, which is printed as well. It has a table per seed, and for each tribe on how many seeds it lived to the end and with how many creatures. The rest is for further study:

- **`summary.jsonl`** has a line per seed and tribe: how many live at the end, the highest number there ever was, when the tribe died out if it did, the latest generation, its crafts, its births, and its deaths by hunger, age and hunters. It also holds the food eaten, the fires and the average genes, where the run recorded them.
- **`runs.jsonl`** has a line per seed: `done`, `failed` or `timeout`, and how long it took.
- **`setup.json`** has the options of the world, the seeds and the seconds, so you can still see later what was played.
- **`seed-N/`** holds everything Evo [recorded](Evo-reference-observed) about that seed, with its printed report in `census.txt`.
- **`flows.jsonl`** appears only for worlds with `--ecology flow`. It says how much light the plants took, how much of that the grazers ate, and how much of that the hunters caught.
- **`gifts.jsonl`** appears only for worlds where creatures [share food](Evo-family-and-bonds-acts#sharing-food). It has a line per seed with the gifts to family and to friends, and `summary.md` shows them in a second table. It does not say how many of each stood near, so more gifts to friends need not mean that friends are preferred.

## How it works

The script starts one Evo per seed and waits. Evo itself uses one thread for a world, so eight seeds on eight cores take about as long as one.

A run that fails is not tried again. The same seed would fail in the same way, because Evo is deterministic. Look in its `census.txt` instead.

A run stopped at `--limit` can leave half a line at the end of a recording, because Evo writes while it plays. The script leaves that piece out and keeps the whole lines before it. So the seed stands in `summary.md` as `timeout`, with its figures up to the last whole line, and the other seeds lose nothing. The averages per tribe in that file count it too, so look at the status before you compare. A broken line anywhere else means a damaged file, and the script stops with an error.

## Experiments as files

For "does this make a difference?" you need a second world to compare with, and some statistics. [Evo experiments as files](Tools-evo_observe-experiments) describes how to write such an experiment down, so that anyone can repeat it, and how to read what comes out.

## The pace of one line

Evo's first start, ONE LINE, begins with a single creature. [Three studies of one family](Tools-evo_observe-studies) measure how fast its descendants find fire, build huts and lay out fields, and how they get through the night.

## The river and its fords

On the river map the family has to find a crossing. [The third study](Tools-evo_observe-studies#do-later-generations-know-the-way) measures whether later generations walk there more directly.

## Tests

`kinetra_evo_observe_seeds` (Linux, Python 3) runs the scripts against a stand-in for Evo, so it takes seconds. It covers a tribe that dies out, a run that fails and one that hangs, a sweep and its ranking, and wrong input. The statistics are checked against small examples worked out by hand, and the three studies against runs written by hand.

```sh
python3 -B -m unittest discover -s tools/evo_observe/tests -v
```
