#!/usr/bin/env python3
"""Checks one point of the experiment history and appends it to results.jsonl in the folder of
the data branch. The point comes from another job's artifact, so it is data: every field is
checked, and the line appended is written anew from the checked values, never copied. See
tools/bench/history/README.md.

Usage: tools/bench/history/append_point.py --point point.json --commit SHA --data <folder>

Exit codes: 0 appended, or the commit already had a point; 2 a point refused.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from pathlib import Path

FORMAT = 1
MAX_BYTES = 200_000
RESULTS = "results.jsonl"
SHA = re.compile(r"^[0-9a-f]{40}$")
DATE = re.compile(r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$")
NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.+:-]{0,63}$")
LAB = re.compile(r"^[a-z0-9][a-z0-9_-]{0,31}$")
FILE = re.compile(r"^labs/[a-z0-9_-]+/experiments/[A-Za-z0-9_.-]+\.json$")
FINGERPRINT = re.compile(r"^[0-9a-f]{8,64}$")
DIGEST = re.compile(r"^[0-9a-f]{16}$")
COMPILER = re.compile(r"^[A-Za-z0-9 ._+()-]{1,64}$")

README = """# Experiment history

The data of [`/bench/`](https://smb-m87.github.io/Kinetra-Lab/bench/): one line of
`results.jsonl` per commit of `main` that CI measured. The Site workflow's `bench-data` job
appends it; nothing else writes this branch. The format and the rules are in
[tools/bench/history](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/history/README.md).
"""


class Refused(Exception):
    pass


def need(condition: bool, what: str) -> None:
    if not condition:
        raise Refused(what)


def text(value: object, pattern: re.Pattern[str], what: str) -> str:
    need(isinstance(value, str) and bool(pattern.match(value)), f"{what}: {value!r}")
    return value  # type: ignore[return-value]


def finite(value: object, what: str) -> float:
    need(isinstance(value, (int, float)) and not isinstance(value, bool)
         and math.isfinite(value), f"{what}: {value!r}")
    return float(value)  # type: ignore[arg-type]


def count(value: object, what: str) -> int:
    need(isinstance(value, int) and not isinstance(value, bool) and 0 < value <= 1_000_000,
         f"{what}: {value!r}")
    return value  # type: ignore[return-value]


def keys(value: object, wanted: set[str], what: str) -> dict:
    need(isinstance(value, dict), f"{what}: not an object")
    need(set(value) == wanted, f"{what}: keys {sorted(value)}, wanted {sorted(wanted)}")  # type: ignore[arg-type]
    return value  # type: ignore[return-value]


def names(value: object, what: str) -> dict:
    need(isinstance(value, dict) and 0 < len(value) <= 64, f"{what}: not 1 to 64 entries")
    for name in value:  # type: ignore[union-attr]
        text(name, NAME, f"{what} name")
    return value  # type: ignore[return-value]


def checked(raw: object, commit: str) -> dict:
    """The point rebuilt from its checked fields."""
    point = keys(raw, {"format", "commit", "kinetra", "date", "run", "compiler", "experiments"},
                 "point")
    need(point["format"] == FORMAT, f"format {point['format']!r}, wanted {FORMAT}")
    need(point["commit"] == commit, f"commit {point['commit']!r}, wanted the run's {commit}")
    run = point["run"]
    need(run is None or (isinstance(run, int) and not isinstance(run, bool) and run > 0),
         f"run: {run!r}")
    experiments = point["experiments"]
    need(isinstance(experiments, list) and 0 < len(experiments) <= 16, "experiments: not 1 to 16")
    made_experiments = []
    for index, raw_entry in enumerate(experiments):
        where = f"experiment {index}"
        entry = keys(raw_entry, {"lab", "file", "fingerprint", "wall_s", "jobs", "variants"}, where)
        made_variants = {}
        for variant, raw_variant in names(entry["variants"], f"{where} variants").items():
            body = keys(raw_variant, {"digest", "scenarios"}, f"{where} {variant}")
            made_scenarios = {}
            for scenario, raw_scenario in names(body["scenarios"], f"{where} {variant}").items():
                cell = keys(raw_scenario, {"runs", "means"}, f"{where} {variant} {scenario}")
                means = cell["means"]
                need(isinstance(means, dict) and len(means) <= 128, f"{where} {variant} means")
                made_scenarios[scenario] = {
                    "runs": count(cell["runs"], f"{where} {variant} {scenario} runs"),
                    "means": {text(c, NAME, "column"): finite(v, f"{where} {variant} {c}")
                              for c, v in means.items()},
                }
            made_variants[variant] = {"digest": text(body["digest"], DIGEST, f"{where} digest"),
                                      "scenarios": made_scenarios}
        made_experiments.append({
            "lab": text(entry["lab"], LAB, f"{where} lab"),
            "file": text(entry["file"], FILE, f"{where} file"),
            "fingerprint": text(entry["fingerprint"], FINGERPRINT, f"{where} fingerprint"),
            "wall_s": finite(entry["wall_s"], f"{where} wall_s"),
            "jobs": count(entry["jobs"], f"{where} jobs"),
            "variants": made_variants,
        })
    files = [e["file"] for e in made_experiments]
    need(len(set(files)) == len(files), "an experiment twice")
    return {
        "format": FORMAT,
        "commit": commit,
        "kinetra": text(point["kinetra"], SHA, "kinetra"),
        "date": text(point["date"], DATE, "date"),
        "run": run,
        "compiler": text(point["compiler"], COMPILER, "compiler"),
        "experiments": made_experiments,
    }


def commits(results: Path) -> set[str]:
    if not results.exists():
        return set()
    found = set()
    for line in results.read_text(encoding="utf-8").splitlines():
        if line.strip():
            found.add(json.loads(line)["commit"])
    return found


def append(point_file: Path, commit: str, data: Path) -> bool:
    """Appends the point; False when the commit already has one. Raises Refused."""
    text(commit, SHA, "the run's commit")
    need(point_file.is_file() and not point_file.is_symlink(), f"{point_file}: not a file")
    size = point_file.stat().st_size
    need(size <= MAX_BYTES, f"{point_file}: {size} bytes, more than {MAX_BYTES}")
    try:
        raw = json.loads(point_file.read_text(encoding="utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise Refused(f"{point_file}: not JSON ({error})") from error
    point = checked(raw, commit)
    results = data / RESULTS
    if commit in commits(results):
        return False
    data.mkdir(parents=True, exist_ok=True)
    readme = data / "README.md"
    if not readme.exists():
        readme.write_text(README, encoding="utf-8")
    with results.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(point, sort_keys=True, separators=(",", ":")) + "\n")
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--point", type=Path, required=True, help="the point's JSON file")
    parser.add_argument("--commit", required=True, help="the commit the CI run measured")
    parser.add_argument("--data", type=Path, required=True, help="the data branch's folder")
    args = parser.parse_args(argv)
    try:
        added = append(args.point, args.commit, args.data)
    except Refused as error:
        print(f"append_point: refused: {error}", file=sys.stderr)
        return 2
    print(f"{args.commit[:7]}: {'appended' if added else 'already in the history'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
