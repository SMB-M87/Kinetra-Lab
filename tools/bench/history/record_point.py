#!/usr/bin/env python3
"""Turns the outputs of `kinetra_bench run` into one point of the experiment history: per
experiment, variant and scenario the mean of every result column of runs.csv, a digest of each
variant's results, and the run's commit, compiler and wall time. See tools/bench/history/README.md.

Usage: tools/bench/history/record_point.py --out point.json [--root <Lab checkout>] [--run ID] DIR...

Only a Release build gives the history its timings; --any-build lets a test record a Debug one or one of a changed tree.

Each DIR is the --output of one `kinetra_bench run` of the same commit.
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

FORMAT = 1
# Not results: the seed and the replay command name a run, and first_violation_tick is a tick
# or empty. The fingerprints are results, but a mean of them means nothing; the digest has them.
NOT_AVERAGED = {"seed", "replay", "fingerprint", "first_violation_tick"}
# Timings of a shared machine: in neither the means nor the digest, so a slower runner changes
# no result. The experiment's wall time is kept on its own.
TIMINGS = {"elapsed_ms", "ticks_per_second", "tick_us"}
SIGNIFICANT = 9


class PointError(Exception):
    pass


def rounded(value: float) -> float:
    """`value` to SIGNIFICANT digits, so a point reads the same on every Python."""
    return float(f"{value:.{SIGNIFICANT}g}")


def number(text: str) -> float | None:
    try:
        value = float(text)
    except ValueError:
        return None
    return value if math.isfinite(value) else None


def variants(rows: list[dict[str, str]], header: list[str]) -> dict[str, dict]:
    """Per variant its digest and, per scenario, the run count and the column means. The first
    two columns are the variant and the scenario (i4sim calls them mode and blueprint)."""
    variant_column, scenario_column = header[0], header[1]
    kept = [c for c in header[2:] if c not in TIMINGS]
    averaged = [c for c in kept if c not in NOT_AVERAGED]
    grouped: dict[str, dict[str, list[dict[str, str]]]] = {}
    for row in rows:
        grouped.setdefault(row[variant_column], {}).setdefault(row[scenario_column], []).append(row)
    made = {}
    for variant, scenarios in grouped.items():
        digest = hashlib.sha256()
        lines = sorted("\x1f".join([scenario] + [row[c] for c in kept])
                       for scenario, runs in scenarios.items() for row in runs)
        for line in lines:
            digest.update(line.encode() + b"\n")
        made[variant] = {"digest": digest.hexdigest()[:16], "scenarios": {}}
        for scenario, runs in scenarios.items():
            means = {}
            for column in averaged:
                values = [number(row[column]) for row in runs if row[column] != ""]
                if values and all(v is not None for v in values):
                    means[column] = rounded(sum(values) / len(values))
            made[variant]["scenarios"][scenario] = {"runs": len(runs), "means": means}
    return made


def experiment(directory: Path) -> tuple[dict, dict]:
    """One experiment's entry of the point, and its run.json."""
    run = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    with (directory / "runs.csv").open(newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        header = list(reader.fieldnames or [])
        rows = list(reader)
    if len(header) < 3 or not rows:
        raise PointError(f"{directory / 'runs.csv'}: no runs")
    text = json.loads(run["experiment"]["text"])
    entry = {
        "lab": text["lab"],
        "file": run["experiment"]["file"],
        "fingerprint": run["experiment"]["fingerprint"],
        "wall_s": round(float(run["wallSeconds"]), 3),
        "jobs": int(run["jobs"]),
        "variants": variants(rows, header),
    }
    return entry, run


def commit_date(root: Path, commit: str) -> str:
    """The commit's date in UTC, `2026-12-11T23:31:01Z`."""
    seconds = subprocess.run(["git", "-C", str(root), "log", "-1", "--format=%ct", commit],
                             check=True, capture_output=True, text=True).stdout.strip()
    return dt.datetime.fromtimestamp(int(seconds), dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def point(directories: list[Path], root: Path, run_id: int | None, any_build: bool = False) -> dict:
    entries, runs = zip(*(experiment(d) for d in directories))
    first = runs[0]
    for run in runs[1:]:
        for key in ("labCommit", "kinetraCommit", "compiler", "buildType"):
            if run[key] != first[key]:
                raise PointError(f"the outputs differ in {key}: {first[key]} and {run[key]}")
    if first["buildType"] != "Release" and not any_build:
        raise PointError(f"a {first['buildType']} build; the history keeps Release results only")
    commit, kinetra = first["labCommit"], first["kinetraCommit"]
    if commit.endswith("-dirty") or kinetra.endswith("-dirty"):
        # A build of a changed tree measured no commit; a test of this script may record it.
        if not any_build:
            raise PointError(f"a build of a changed tree ({commit}, Kinetra {kinetra}); "
                             "the history keeps commits only")
        commit, kinetra = commit.removesuffix("-dirty"), kinetra.removesuffix("-dirty")
    files = [e["file"] for e in entries]
    if len(set(files)) != len(files):
        raise PointError("an experiment is given twice")
    return {
        "format": FORMAT,
        "commit": commit,
        "kinetra": kinetra,
        "date": commit_date(root, commit),
        "run": run_id,
        "compiler": first["compiler"],
        "experiments": sorted(entries, key=lambda e: e["file"]),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, required=True, help="the point's JSON file")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[3],
                        help="the Lab checkout, for the commit's date (default: this one)")
    parser.add_argument("--run", type=int, help="the CI run that measured it")
    parser.add_argument("--any-build", action="store_true",
                        help="accept a build that is not Release or of a changed tree, for a test of this script")
    parser.add_argument("outputs", type=Path, nargs="+", help="outputs of kinetra_bench run")
    args = parser.parse_args(argv)
    try:
        made = point(args.outputs, args.root, args.run, args.any_build)
    except (PointError, OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
        print(f"record_point: {error}", file=sys.stderr)
        return 2
    args.out.write_text(json.dumps(made, sort_keys=True, separators=(",", ":")) + "\n",
                        encoding="utf-8")
    print(f"{args.out}: {len(made['experiments'])} experiments of {made['commit'][:7]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
