#!/usr/bin/env python3
"""Runs Evo headless on many seeds in parallel, each observed (--observe), and sums them up.

Each seed runs `kinetra_evo --seed N --seconds S --report S --observe OUTPUT/seed-N` with the
given world options, on its own thread, within a time limit. The runner writes
`OUTPUT/runs.jsonl`, a line per seed with its status and wall time, `OUTPUT/summary.jsonl`, a
line per seed and tribe from the seed's `tribes.jsonl`, and `OUTPUT/summary.md`, the same as a
table. Where creatures share food (`--acts share`), `OUTPUT/gifts.jsonl` holds a line per seed with
the gifts to kin and to friends, and the summary a second table. `OUTPUT/setup.json` holds the world's
options, the seeds and the seconds, as experiments.py writes them. A seed stopped at `--limit` has the
status `timeout`; a last line that it left half written does not count, its whole lines do.
Exit codes: 0 every run done, 1 a run failed or ran out of time, 2 invalid input.

Example (issue 634):
    tools/evo_observe/observe_seeds.py --seeds 1-8 --seconds 7200 --output /tmp/observed
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_PROGRAM = ROOT / "build-release" / ("kinetra_evo.exe" if os.name == "nt" else "kinetra_evo")
DEFAULT_WORLD = ["--graduates", "--habitat", "open", "--settle"]
CRAFTS = ["fire", "building", "farming", "wheel", "smelting", "engine", "mining"]


@dataclass
class Run:
    seed: int
    status: str
    seconds: float
    returncode: int | None


def parse_seeds(text: str) -> list[int]:
    seeds: set[int] = set()
    for part in text.split(","):
        part = part.strip()
        if not part:
            raise ValueError(f"empty seed in {text!r}")
        first, _, last = part.partition("-")
        low, high = int(first), int(last or first)
        if low < 0 or high < low:
            raise ValueError(f"invalid seed range {part!r}")
        seeds.update(range(low, high + 1))
    return sorted(seeds)


def run_seed(program: Path, seed: int, seconds: int, world: list[str], output: Path, limit: float) -> Run:
    directory = output / f"seed-{seed}"
    directory.mkdir(parents=True, exist_ok=True)
    for earlier in directory.glob("*.jsonl"):
        earlier.unlink()
    command = [str(program), "--seed", str(seed), "--seconds", str(seconds), "--report", str(seconds),
               "--observe", str(directory), *world]
    start = time.monotonic()
    with open(directory / "census.txt", "wb") as census:
        try:
            done = subprocess.run(command, stdout=census, stderr=subprocess.STDOUT, timeout=limit, check=False)
        except subprocess.TimeoutExpired:
            return Run(seed, "timeout", time.monotonic() - start, None)
    status = "done" if done.returncode == 0 else "failed"
    return Run(seed, status, time.monotonic() - start, done.returncode)


LAST = ("eaten", "fires", "size", "size_spread", "elongation", "boldness", "curiosity", "sociability",
        "time_constant", "mutation_chance", "mutation_strength")


def read_recording(path: Path) -> list[dict]:
    *whole, unended = path.read_bytes().split(b"\n")
    rows = [json.loads(line) for line in whole]
    try:
        return [*rows, json.loads(unended)]
    except ValueError:
        return rows


def summarize_seed(directory: Path) -> list[dict]:
    path = directory / "tribes.jsonl"
    if not path.exists():
        return []
    tribes: dict[int, dict] = {}
    for row in read_recording(path):
        if row["role"] != "grazer":
            continue
        tribe = tribes.setdefault(row["tribe"], {
            "tribe": row["tribe"], "school": row["school"], "peak": 0, "gone_at": None,
            "max_generation": 0, "crafts": [], "births": 0, "starved": 0, "aged": 0, "caught": 0,
        })
        tribe["peak"] = max(tribe["peak"], row["living"])
        tribe["living"] = row["living"]
        tribe["seconds"] = row["seconds"]
        tribe["max_generation"] = max(tribe["max_generation"], row["max_generation"])
        for key in LAST:
            if key in row:
                tribe[key] = row[key]
        for key in ("births", "starved", "aged", "caught"):
            tribe[key] += row[key]
        if row["living"] == 0 and tribe["gone_at"] is None:
            tribe["gone_at"] = row["seconds"]
        elif row["living"] > 0:
            tribe["gone_at"] = None
        known = [craft for craft in CRAFTS if row.get("knowing", {}).get(craft, 0) > 0]
        tribe["crafts"] = [craft for craft in CRAFTS if craft in known or craft in tribe["crafts"]]
    return [tribes[key] for key in sorted(tribes)]


def summarize_flows(directory: Path) -> dict | None:
    path = directory / "ledger.jsonl"
    if not path.exists():
        return None
    light = eaten = caught = 0.0
    seconds = 0.0
    for row in read_recording(path):
        light += row["flows"]["light"]
        eaten += row["flows"]["eaten"]
        caught += row["flows"]["caught"]
        seconds = row["seconds"]
    return {"seconds": seconds, "light": light, "eaten": eaten, "caught": caught,
            "efficiency_grazers": eaten / light if light > 0 else None,
            "efficiency_hunters": caught / eaten if eaten > 0 else None}


def summarize_gifts(directory: Path) -> dict | None:
    path = directory / "gifts.jsonl"
    if not path.exists():
        return None
    total = {"to_kin": 0, "energy_to_kin": 0.0, "to_friends": 0, "energy_to_friends": 0.0}
    for row in read_recording(path):
        for key in total:
            total[key] += row[key]
    return total


def percent(share: float | None) -> str:
    return "" if share is None else f"{100 * share:.2f}%"


def write_summary(output: Path, runs: list[Run]) -> None:
    with open(output / "runs.jsonl", "w", encoding="utf-8") as file:
        for run in runs:
            file.write(json.dumps({"seed": run.seed, "status": run.status, "wall_seconds": round(run.seconds, 3),
                                   "returncode": run.returncode}) + "\n")
    rows = []
    for run in runs:
        for tribe in summarize_seed(output / f"seed-{run.seed}"):
            rows.append({"seed": run.seed, **tribe})
    with open(output / "summary.jsonl", "w", encoding="utf-8") as file:
        for row in rows:
            file.write(json.dumps(row) + "\n")
    lines = ["| Seed | Status | Wall s | Tribe | Living at end | Peak | Gone at s | Max generation | Crafts |",
             "| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: | --- |"]
    for run in runs:
        tribes = [row for row in rows if row["seed"] == run.seed]
        if not tribes:
            lines.append(f"| {run.seed} | {run.status} | {run.seconds:.1f} | | | | | | |")
        for row in tribes:
            gone = "" if row["gone_at"] is None else f"{row['gone_at']:.0f}"
            lines.append(f"| {run.seed} | {run.status} | {run.seconds:.1f} | {row['school']} | {row['living']} | "
                         f"{row['peak']} | {gone} | {row['max_generation']} | {', '.join(row['crafts'])} |")
    schools = sorted({row["school"] for row in rows}, key=lambda name: min(r["tribe"] for r in rows
                                                                            if r["school"] == name))
    if schools:
        lines += ["", "| Tribe | Seeds alive at the end | Mean living at the end |", "| --- | ---: | ---: |"]
        for school in schools:
            of = [row for row in rows if row["school"] == school]
            alive = sum(1 for row in of if row["living"] > 0)
            mean = sum(row["living"] for row in of) / len(of)
            lines.append(f"| {school} | {alive} of {len(of)} | {mean:.1f} |")
    flows = []
    for run in runs:
        summed = summarize_flows(output / f"seed-{run.seed}")
        if summed is not None:
            flows.append({"seed": run.seed, **summed})
    (output / "flows.jsonl").unlink(missing_ok=True)
    if flows:
        with open(output / "flows.jsonl", "w", encoding="utf-8") as file:
            for row in flows:
                file.write(json.dumps(row) + "\n")
        lines += ["", "| Seed | Light taken | Eaten | Caught | Plants to grazers | Grazers to hunters |",
                  "| ---: | ---: | ---: | ---: | ---: | ---: |"]
        for row in flows:
            lines.append(f"| {row['seed']} | {row['light']:.0f} | {row['eaten']:.0f} | {row['caught']:.1f} | "
                         f"{percent(row['efficiency_grazers'])} | {percent(row['efficiency_hunters'])} |")
    gifts = []
    for run in runs:
        given = summarize_gifts(output / f"seed-{run.seed}")
        if given is not None:
            gifts.append({"seed": run.seed, **given})
    (output / "gifts.jsonl").unlink(missing_ok=True)
    if gifts:
        with open(output / "gifts.jsonl", "w", encoding="utf-8") as file:
            for row in gifts:
                file.write(json.dumps(row) + "\n")
        lines += ["", "| Seed | Gifts to kin | Energy | Gifts to friends | Energy |",
                  "| ---: | ---: | ---: | ---: | ---: |"]
        for row in gifts:
            lines.append(f"| {row['seed']} | {row['to_kin']} | {row['energy_to_kin']:.1f} | {row['to_friends']} | "
                         f"{row['energy_to_friends']:.1f} |")
    (output / "summary.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_setup(output: Path, world: list[str], seeds: list[int], seconds: int) -> None:
    (output / "setup.json").write_text(json.dumps({"world": world, "seeds": seeds, "seconds": seconds}) + "\n",
                                      encoding="utf-8")


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=DEFAULT_PROGRAM, help="kinetra_evo to run")
    parser.add_argument("--seeds", default="1-8", help="seeds, as 1-8 or 1,3,5 (default 1-8)")
    parser.add_argument("--seconds", type=int, default=7200, help="simulated seconds per run (default 7200)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1, help="runs at once (default: every core)")
    parser.add_argument("--limit", type=float, default=3600, help="wall seconds a run may take (default 3600)")
    parser.add_argument("--output", type=Path, required=True, help="directory for the runs and the summary")
    parser.add_argument("world", nargs="*", help="world options after --, by default the release's world: "
                                                 + " ".join(DEFAULT_WORLD))
    options = parser.parse_args(arguments)
    try:
        seeds = parse_seeds(options.seeds)
    except ValueError as error:
        print(f"observe_seeds: {error}", file=sys.stderr)
        return 2
    if options.seconds < 1 or options.jobs < 1 or options.limit <= 0:
        print("observe_seeds: --seconds, --jobs and --limit must be positive", file=sys.stderr)
        return 2
    if not options.program.is_file():
        print(f"observe_seeds: no program at {options.program}; build kinetra_evo with the release preset",
              file=sys.stderr)
        return 2
    world = options.world or DEFAULT_WORLD
    options.output.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=options.jobs) as pool:
        runs = list(pool.map(lambda seed: run_seed(options.program, seed, options.seconds, world, options.output,
                                                   options.limit), seeds))
    write_summary(options.output, runs)
    write_setup(options.output, world, seeds, options.seconds)
    print((options.output / "summary.md").read_text(encoding="utf-8"), end="")
    failed = [run for run in runs if run.status != "done"]
    for run in failed:
        print(f"observe_seeds: seed {run.seed} {run.status}; see {options.output / f'seed-{run.seed}' / 'census.txt'}",
              file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
