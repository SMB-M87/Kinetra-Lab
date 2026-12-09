# Observing Evo on many seeds

`observe_seeds.py` runs [Evo](../../labs/evo/README.md) without a window on many seeds at once, each [observed](../../labs/evo/README.md#observing-a-run) with `--observe`, and sums up how each tribe fared ([issue 634](https://github.com/SMB-M87/Kinetra-Lab/issues/634)). A run on many seeds is how a claim about Evo is measured ([Evo's own rules](../../.agents/README.md#evos-own-rules)); this script does the bookkeeping.

[Evo](../../labs/evo/README.md) · [Evo's reference](../../labs/evo/reference.md#observed-runs) · [Experiment harness](../bench/README.md) · [Documentation index](../../docs/README.md)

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
| `summary.jsonl` | A line per seed and grazer tribe: `living` and `seconds` at the last observation, `peak`, `gone_at` (the first observation from which nobody of the tribe lived again, or null), `max_generation`, the `crafts` anybody of it knew, and the sums of `births`, `starved`, `aged` and `caught` |
| `summary.md` | The same as a table, and per tribe the seeds on which it lived to the end and its mean living there; printed as well |

Exit codes: 0 every run done; 1 a run failed or ran out of time, after the rest are summed up; 2 invalid input or no program.

## How it works

The script starts one `kinetra_evo` per seed from a pool of `--jobs` threads and waits for each within `--limit`. A run is deterministic, so a failed run is not tried again: its `census.txt` says why. The summary reads only `tribes.jsonl`; whatever else a study asks of the runs it reads from the files of each seed. Evo's program itself stays on one thread per world.

## Tests

`kinetra_evo_observe_seeds` (Linux, Python 3) runs the script against a stand-in for `kinetra_evo` written by the test: the command each seed gets, the summary of a tribe that dies out and of one that lives, a run that fails and one that hangs, and refused input.

```sh
python3 -B -m unittest discover -s tools/evo_observe/tests -v
```
