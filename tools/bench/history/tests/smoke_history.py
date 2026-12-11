"""The experiment history end to end on real outputs: kinetra_bench runs each lab's smoke.json,
then record_point.py, append_point.py and build_page.py run as CI and the Site workflow run them.
Also checks that every column charts.json charts is a column of its lab's runs.csv.

Usage: python3 smoke_history.py --bench <kinetra_bench> --work <empty folder>
"""

from __future__ import annotations

import argparse
import csv
import json
import shutil
import subprocess
import sys
from pathlib import Path

HISTORY = Path(__file__).resolve().parents[1]
ROOT = HISTORY.parents[2]


def run(*args: str | Path) -> str:
    done = subprocess.run([str(a) for a in args], cwd=ROOT, capture_output=True, text=True)
    if done.returncode != 0:
        sys.exit(f"{' '.join(map(str, args))} failed ({done.returncode}):\n{done.stdout}{done.stderr}")
    return done.stdout


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bench", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    shutil.rmtree(args.work, ignore_errors=True)
    args.work.mkdir(parents=True)
    charts = json.loads((HISTORY / "charts.json").read_text(encoding="utf-8"))

    outputs = []
    smoke_charts = {"experiments": []}
    for experiment in charts["experiments"]:
        lab = Path(experiment["file"]).parts[1]
        smoke = f"labs/{lab}/experiments/smoke.json"
        out = args.work / lab
        run(args.bench, "run", smoke, "--output", out, "--jobs", "2")
        with (out / "runs.csv").open(newline="", encoding="utf-8") as handle:
            header = next(csv.reader(handle))
        missing = [c["column"] for c in experiment["charts"] if c["column"] not in header]
        if missing:
            sys.exit(f"charts.json charts columns that {lab}'s runs.csv lacks: {missing}")
        outputs.append(out)
        smoke_charts["experiments"].append(dict(experiment, file=smoke))

    point = args.work / "point.json"
    run(sys.executable, "-B", HISTORY / "record_point.py", "--out", point, "--run", "1",
        "--any-build", *outputs)
    commit = json.loads(point.read_text(encoding="utf-8"))["commit"]
    data = args.work / "data"
    run(sys.executable, "-B", HISTORY / "append_point.py", "--point", point, "--commit", commit,
        "--data", data)
    again = run(sys.executable, "-B", HISTORY / "append_point.py", "--point", point, "--commit",
                commit, "--data", data)
    if "already in the history" not in again:
        sys.exit(f"a second append of {commit[:7]} was not skipped: {again}")

    charts_file = args.work / "charts.json"
    charts_file.write_text(json.dumps(smoke_charts), encoding="utf-8")
    page = run(sys.executable, "-B", HISTORY / "build_page.py", "--data", data / "results.jsonl",
               "--charts", charts_file, "--out", args.work / "site" / "bench").strip()
    text = Path(page).read_text(encoding="utf-8")
    sparks = sum(len(e["charts"]) for e in smoke_charts["experiments"])
    if text.count('<svg class="spark"') < sparks or "<script" in text or "No results yet" in text:
        sys.exit(f"{page}: not the expected charts")
    print(f"history of {commit[:7]}: {len(outputs)} experiments, page {page}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
