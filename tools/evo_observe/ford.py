#!/usr/bin/env python3
"""Then and now on the river map: whether a later generation walks to the ford more directly (issue 1119).

Reads the seeds that `observe_seeds.py` wrote, each run with `--habitat river --one-founder --settle`,
and their `trips.jsonl`: one line per trip of a grazer from its camp, or its birth, to the first
stone it picked up on the far bank. A trip's directness is the shortest walk through a ford divided
by the length it walked, from 0 to 1. Per seed it compares "then", the earliest generation with at
least `--least` trips, with "now", the latest such generation: the median directness, the median
seconds and the share of trips through the narrow ford. A seed has learned the ford when now's
directness is at least `--factor` times then's and most of now's trips take the narrow ford.
Standard library only; it reads, it runs nothing.

    tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output OUT \
        -- --graduates --settle --one-founder --habitat river
    tools/evo_observe/ford.py OUT
"""

from __future__ import annotations

import argparse
import json
import statistics
import sys
from dataclasses import dataclass, field
from pathlib import Path

LEAST_TRIPS = 3
FACTOR = 1.5


@dataclass
class Trip:
    generation: int
    seconds: float
    directness: float
    narrow: bool
    knew: bool


@dataclass
class Group:
    generation: int
    trips: list[Trip]

    @property
    def directness(self) -> float:
        return statistics.median(trip.directness for trip in self.trips)

    @property
    def seconds(self) -> float:
        return statistics.median(trip.seconds for trip in self.trips)

    @property
    def narrow(self) -> float:
        return sum(trip.narrow for trip in self.trips) / len(self.trips)


@dataclass
class Seed:
    seed: int
    trips: list[Trip] = field(default_factory=list)
    then: Group | None = None
    now: Group | None = None

    def learned(self, factor: float) -> bool:
        if self.then is None or self.now is None or self.now.generation == self.then.generation:
            return False
        return self.now.directness >= factor * self.then.directness and self.now.narrow > 0.5


def read_jsonl(path: Path) -> list[dict]:
    if not path.exists():
        return []
    with path.open(encoding="utf-8") as lines:
        return [json.loads(line) for line in lines if line.strip()]


def trip_of(line: dict, tick_seconds: float) -> Trip:
    walked = float(line["walked"])
    directness = min(1.0, float(line["shortest"]) / walked) if walked > 0 else 1.0
    return Trip(
        generation=int(line["generation"]),
        seconds=(int(line["end_tick"]) - int(line["start_tick"])) * tick_seconds,
        directness=directness,
        narrow=line["ford"] == "narrow",
        knew=bool(line.get("knew", False)),
    )


def seed_of(seed_dir: Path, seed: int, least: int = LEAST_TRIPS) -> Seed:
    run = json.loads((seed_dir / "run.json").read_text(encoding="utf-8"))
    tick_seconds = float(run["tick_seconds"])
    found = Seed(seed=seed, trips=[trip_of(line, tick_seconds) for line in read_jsonl(seed_dir / "trips.jsonl")])
    by_generation: dict[int, list[Trip]] = {}
    for trip in found.trips:
        by_generation.setdefault(trip.generation, []).append(trip)
    groups = [Group(generation, trips) for generation, trips in sorted(by_generation.items()) if len(trips) >= least]
    if groups:
        found.then, found.now = groups[0], groups[-1]
    return found


def seeds(output: Path, least: int = LEAST_TRIPS) -> list[Seed]:
    found = []
    for seed_dir in output.glob("seed-*"):
        if (seed_dir / "run.json").exists():
            found.append(seed_of(seed_dir, int(seed_dir.name.removeprefix("seed-")), least))
    return sorted(found, key=lambda seed: seed.seed)


def group_cell(group: Group | None) -> str:
    if group is None:
        return "—"
    return (
        f"gen {group.generation}: {group.directness:.2f}, {group.seconds:.0f} s, "
        f"{group.narrow:.0%} narrow ({len(group.trips)} trips)"
    )


def report(found: list[Seed], factor: float = FACTOR) -> str:
    rows = ["| Seed | Trips | Then | Now | Learned |", "| --- | --- | --- | --- | --- |"]
    for seed in found:
        learned = "yes" if seed.learned(factor) else "no"
        rows.append(f"| {seed.seed} | {len(seed.trips)} | {group_cell(seed.then)} | {group_cell(seed.now)} | {learned} |")
    lines = ["\n".join(rows), ""]
    compared = [seed for seed in found if seed.then and seed.now and seed.now.generation != seed.then.generation]
    if compared:
        then = [seed.then.directness for seed in compared if seed.then]
        now = [seed.now.directness for seed in compared if seed.now]
        then_seconds = [seed.then.seconds for seed in compared if seed.then]
        now_seconds = [seed.now.seconds for seed in compared if seed.now]
        lines.append(
            f"- Directness, median over {len(compared)} seeds: then {statistics.median(then):.2f}, "
            f"now {statistics.median(now):.2f}"
        )
        lines.append(
            f"- Seconds to the stone, median: then {statistics.median(then_seconds):.0f}, "
            f"now {statistics.median(now_seconds):.0f}"
        )
    learned = sum(1 for seed in found if seed.learned(factor))
    lines.append(f"- Learned the ford (now ≥ {factor:g} × then, most of now through the narrow ford): "
                 f"{learned} of {len(found)} seeds")
    trips = [trip for seed in found for trip in seed.trips]
    for knew in (False, True):
        chosen = [trip for trip in trips if trip.knew == knew]
        if chosen:
            lines.append(
                f"- Trips by grazers who {'knew' if knew else 'did not know'} ACROSS: {len(chosen)}, "
                f"directness {statistics.median(trip.directness for trip in chosen):.2f}, "
                f"{statistics.median(trip.seconds for trip in chosen):.0f} s, "
                f"{sum(trip.narrow for trip in chosen) / len(chosen):.0%} narrow"
            )
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="the --output of observe_seeds.py")
    parser.add_argument("--least", type=int, default=LEAST_TRIPS, help="trips a generation needs to be compared")
    parser.add_argument("--factor", type=float, default=FACTOR, help="how much more direct now must be")
    arguments = parser.parse_args(argv)
    found = seeds(arguments.output, arguments.least)
    if not found:
        print(f"No observed seeds in {arguments.output}", file=sys.stderr)
        return 2
    print(report(found, arguments.factor))
    return 0


if __name__ == "__main__":
    sys.exit(main())
