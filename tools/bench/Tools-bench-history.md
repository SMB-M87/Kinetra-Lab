# Experiment history: did a lab slowly get worse?

Some changes make a lab a little worse without anyone noticing at the time. So after every merge the same experiments are played again and the results are kept. A web page draws them as lines over time: [the experiment results](https://smb-m87.github.io/Kinetra-Lab/bench/). A flat line means that nothing changed; a step means that a merge changed how a lab behaves.

## Table of contents

- [Reading the page](#reading-the-page)
- [What is measured](#what-is-measured)
- [How a point gets there](#how-a-point-gets-there)
- [What a point holds](#what-a-point-holds)
- [Trying it yourself](#trying-it-yourself)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## Reading the page

Each experiment has a table: a row per variant, a column per measure. An arrow tells whether higher or lower is better. In each cell is a small line over the last 100 measured commits, oldest on the left, with the newest value under it. Hover over a point to see its commit.

Three things help to read it well:

- **Each line has its own scale.** Otherwise one variant that is far from the rest would press all others flat. The scale always spans at least 2 % of the value, so a tiny change also looks tiny.
- **A line breaks** where the experiment itself or the compiler changed. The results before and after cannot be compared, so nothing joins them.
- **"Where the results changed"** lists every step, newest first: which variant, from what to what, and the commits in between. Not every commit is measured, so the cause lies *somewhere* in that range and not always in its last commit.

A step is not necessarily a fault. Most changes of behavior are intended and were judged in their pull request, which is why the tool does not comment on pull requests. The page is there for the step nobody expected.

## What is measured

The standard experiment of i4sim, Demo and Dotio, the same files that guard a restructuring against unwanted change. [charts.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/charts.json) lists them and says which measures are drawn. Evo's standard experiment is not among them. All three together take a few minutes on four cores.

The results of such a run depend only on the code and the compiler, not on the machine or on luck. A line therefore moves only at a commit that really changed what a lab does.

Time is different. A shared machine can be 10 % faster or slower from one run to the next. So only the total time of each experiment is kept, in a chart of its own, to be read as a trend over many commits.

## How a point gets there

```mermaid
flowchart LR
    Push["push to main"] --> Bench["job bench: plays the experiments,<br/>may only read"]
    Bench --> Artifact["bench-point: one small file"]
    Artifact --> Data["job bench-data: checks every field,<br/>may write"]
    Data --> Branch["branch bench-data"]
    Branch --> Site["the page /bench/"]
```

*Takeaway:* the job that runs the project's code cannot write, and the job that can write runs nothing it received.

That split is for safety. A build runs a great deal of code, so it gets no right to change the repository. The second job, in [after-ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml), takes one file, reads it as plain data, checks each field and writes the line itself. It refuses a point that belongs to another commit.

The measurement never blocks anyone: when it fails or is slow, `main` stays green, and that commit simply gets no point. A change of documentation only gets none either. If two runs want to add a point at the same moment, the second one fetches the first one's and tries again, up to five times.

[After a merge](Work-ci-site) tells how the page itself is published.

## What a point holds

The history is one file, `results.jsonl`, on the branch `bench-data`, which shares nothing with `main`. Each line is one measured commit:

| Field | Meaning |
| --- | --- |
| `commit`, `kinetra`, `date` | Lab's commit, the Kinetra commit it uses, and when it was made |
| `run`, `compiler` | The CI run and the compiler |
| `experiments[]` | Per experiment its file, a fingerprint of its text, the time and the threads |
| `means` | Per variant and scenario the average of every measure, not only of those drawn |
| `digest` | A fingerprint of all results of a variant |
| `format` | The version of this layout, now 1 |

The digest notices what averages hide. If two runs change in opposite directions, the average stays put, but the digest differs, and the page lists the change.

Every measure is kept, so a chart that is added later has its past from the first day. A line is about 36 kB; a line above 200 kB is refused.

## Trying it yourself

```sh
cmake --preset release && cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/history/demo
python3 tools/bench/history/record_point.py --out /tmp/history/point.json /tmp/history/demo
python3 tools/bench/history/append_point.py --point /tmp/history/point.json \
    --commit "$(git rev-parse HEAD)" --data /tmp/history/data
python3 tools/bench/history/build_page.py --data /tmp/history/data/results.jsonl --out /tmp/history/site/bench
```

To draw the real history, fetch it first:

```sh
git fetch origin bench-data && git show FETCH_HEAD:results.jsonl > /tmp/results.jsonl
python3 tools/bench/history/build_page.py --data /tmp/results.jsonl --out /tmp/history/site/bench
```

## Changing this tool

- **Another measure:** add it to `charts.json`. A test fails when the lab does not write that column.
- **Another experiment:** add it to `charts.json` too, and look at the time: the step in CI may take 15 minutes. Its history begins at the merge.
- **A changed experiment** needs nothing. Its fingerprint differs, so its line starts anew.
- **A new field:** raise `FORMAT` in `record_point.py` and `append_point.py` together, and let `build_page.py` go on reading the old format.

## Tests

`kinetra_bench_history` ([test_history.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/tests/test_history.py)) checks the three scripts on made-up data: what is refused, that adding a point twice changes nothing, where a line breaks and which pull requests a step names. `kinetra_bench_history_smoke` ([smoke_history.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/tests/smoke_history.py)) runs them on real output of each lab.
