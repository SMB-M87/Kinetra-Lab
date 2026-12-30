#!/usr/bin/env python3
"""The pace of one line: when a meadow founded by one grazer reaches each step (issue 945).

Reads the seeds that `observe_seeds.py` wrote, each run with `--one-founder --settle`, and
prints per seed the simulated second and the generation at which the line reached CHILD, CAMP,
FIRE, HUT and FIELD, or when it died out; then how many seeds saw FIRE before the first night
and HUT within the deadline. A last line that a stopped seed left half written does not count, its
whole lines do. Standard library only; it reads, it runs nothing.

    tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output OUT \
        -- --graduates --settle --one-founder
    tools/evo_observe/pace.py OUT
"""

from __future__ import annotations

import argparse
import json
import statistics
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from observe_seeds import read_recording  # noqa: E402

STEPS = ("CHILD", "CAMP", "FIRE", "HUT", "FIELD")
NIGHT_SECONDS = 240.0
DEADLINE_SECONDS = 600.0
COUNTED_MINUTES = (1, 4, 10)


@dataclass
class Pace:
    seed: int
    steps: dict[str, tuple[float, int]] = field(default_factory=dict)
    died_out: float | None = None
    living: int = 0
    max_generation: int = 0
    living_at: dict[int, int] = field(default_factory=dict)


def read_jsonl(path: Path) -> list[dict]:
    return read_recording(path) if path.exists() else []


def step_of(event: dict) -> str | None:
    kind = event.get("kind")
    if kind == "camp_founded":
        return "CAMP"
    if kind == "fire_lit":
        return "FIRE"
    if kind == "built" and event.get("craft") == "building":
        return "HUT"
    if kind == "built" and event.get("craft") == "farming":
        return "FIELD"
    return None


def pace_of(seed_dir: Path, seed: int) -> Pace:
    run = json.loads((seed_dir / "run.json").read_text(encoding="utf-8"))
    tick_seconds = float(run["tick_seconds"])
    lineage = [line for line in read_jsonl(seed_dir / "lineage.jsonl") if line.get("role") != "hunter"]
    events = read_jsonl(seed_dir / "events.jsonl")
    tribes = read_jsonl(seed_dir / "tribes.jsonl")

    births = sorted((line["tick"], line["generation"]) for line in lineage if line["event"] == "born")
    hunters = {line["id"] for line in read_jsonl(seed_dir / "lineage.jsonl") if line.get("role") == "hunter"}

    def generation_at(tick: int) -> int:
        front = 0
        for born, generation in births:
            if born > tick:
                break
            front = max(front, generation)
        return front

    pace = Pace(seed=seed)

    def reach(step: str, tick: int) -> None:
        if step not in pace.steps:
            pace.steps[step] = (tick * tick_seconds, generation_at(tick))

    if births:
        reach("CHILD", births[0][0])
    for event in sorted(events, key=lambda event: event["tick"]):
        step = step_of(event)
        if step:
            reach(step, event["tick"])

    living = 0
    ordered = sorted(lineage, key=lambda line: line["tick"])
    for index, line in enumerate(ordered):
        if line["event"] in ("present", "born", "founded"):
            living += 1
        elif line["event"] == "died" and line["id"] not in hunters:
            living -= 1
        tick_ends = index + 1 == len(ordered) or ordered[index + 1]["tick"] != line["tick"]
        if tick_ends:
            if living == 0 and pace.died_out is None:
                pace.died_out = line["tick"] * tick_seconds
            elif living > 0:
                pace.died_out = None
    pace.living = living
    for line in tribes:
        if line.get("role") == "grazer" and line.get("seconds") is not None:
            minute = round(line["seconds"] / 60)
            if abs(line["seconds"] - 60 * minute) < 1e-3:
                pace.living_at[minute] = pace.living_at.get(minute, 0) + line["living"]
    pace.max_generation = max([generation for _, generation in births] + [0])
    return pace


def paces(output: Path) -> list[Pace]:
    found = []
    for seed_dir in output.glob("seed-*"):
        if (seed_dir / "run.json").exists():
            found.append(pace_of(seed_dir, int(seed_dir.name.removeprefix("seed-"))))
    return sorted(found, key=lambda pace: pace.seed)


def cell(pace: Pace, step: str) -> str:
    if step not in pace.steps:
        return "—"
    seconds, generation = pace.steps[step]
    return f"{seconds:.0f} s (gen {generation})"


def report(found: list[Pace], night: float = NIGHT_SECONDS, deadline: float = DEADLINE_SECONDS) -> str:
    counted = " | ".join(f"Living at {minute} min" for minute in COUNTED_MINUTES)
    rows = [
        "| Seed | " + " | ".join(STEPS) + f" | {counted} | End |",
        "| --- |" + " --- |" * (len(STEPS) + len(COUNTED_MINUTES) + 1),
    ]
    for pace in found:
        end = (
            f"died out at {pace.died_out:.0f} s"
            if pace.died_out is not None and pace.living == 0
            else f"{pace.living} living, gen {pace.max_generation}"
        )
        steps = " | ".join(cell(pace, step) for step in STEPS)
        living = " | ".join(str(pace.living_at.get(minute, "—")) for minute in COUNTED_MINUTES)
        rows.append(f"| {pace.seed} | {steps} | {living} | {end} |")
    lines = ["\n".join(rows), ""]
    for step in STEPS:
        reached = [pace.steps[step] for pace in found if step in pace.steps]
        if reached:
            seconds = [time for time, _ in reached]
            generations = [generation for _, generation in reached]
            lines.append(
                f"- {step}: {len(reached)} of {len(found)} seeds, median {statistics.median(seconds):.0f} s "
                f"({min(seconds):.0f} to {max(seconds):.0f}), generation {statistics.median(generations):g} "
                f"({min(generations)} to {max(generations)})"
            )
        else:
            lines.append(f"- {step}: 0 of {len(found)} seeds")
    fire = sum(1 for pace in found if "FIRE" in pace.steps and pace.steps["FIRE"][0] <= night)
    hut = sum(1 for pace in found if "HUT" in pace.steps and pace.steps["HUT"][0] <= deadline)
    lines.append(f"- FIRE before the first night ({night:.0f} s): {fire} of {len(found)} seeds")
    lines.append(f"- HUT within {deadline:.0f} s: {hut} of {len(found)} seeds")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="the --output of observe_seeds.py")
    parser.add_argument("--night", type=float, default=NIGHT_SECONDS, help="second of the first night")
    parser.add_argument("--deadline", type=float, default=DEADLINE_SECONDS, help="second HUT is due by")
    arguments = parser.parse_args(argv)
    found = paces(arguments.output)
    if not found:
        print(f"No observed seeds in {arguments.output}", file=sys.stderr)
        return 2
    print(report(found, arguments.night, arguments.deadline))
    return 0


if __name__ == "__main__":
    sys.exit(main())
