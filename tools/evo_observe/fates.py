#!/usr/bin/env python3
"""The fates of observed worlds: which tribes last, or how far one family comes (issues 634 and 644).

Reads folders that `observe_seeds.py` or `experiments.py` wrote, one for each world, and prints
Markdown. First a line per world, the mean over its seeds. Then, for a world of several tribes, a line per
seed and tribe with its living every ten minutes, on how many seeds each tribe lasted, what set the tribe
that lasted apart in the first ten minutes, and how each tribe began. For a world of one founder, how many
seeds reached each step, with the median minute, and a line per seed. A tribe lasted when it is the only one
alive at the end; RIVER is the river in sight, ACROSS the first stone brought from its far bank. A family
that starts at the river has it in sight from minute 0: the world records no event for that, so the start is
read from the `setup.json` that both scripts write beside the seeds. Only the large world (`--habitat
regions`) tells when the river comes in sight, so RIVER is left out for another map. Seeds that did not
finish are named and count in no figure. Folders of the same name are told apart by the folders above them.
Standard library only; it reads, it runs nothing.

    tools/evo_observe/experiments.py --output OUT tools/evo_observe/examples/v0_3_0/control.json
    tools/evo_observe/fates.py OUT/runs/*
"""

from __future__ import annotations

import argparse
import json
import os
import re
import statistics
import sys
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from pace import read_jsonl  # noqa: E402

STEPS = ("RIVER", "FIRE", "ACROSS", "HUT", "FIELD", "CART", "KILN", "ENGINE", "MINE")
BUILT = {"building": "HUT", "farming": "FIELD", "smelting": "KILN", "engine": "ENGINE", "mining": "MINE"}
CART = re.compile(r"^First cart made at ([\d.]+) s$", re.MULTILINE)
EARLY_SECONDS = 600.0
START_MINUTES = (1, 2, 5, 10)
FED_MINUTES = (2, 10)
MEASURES = ("living", "eaten", "births", "starved", "aged", "caught", "energy", "fire", "diligence", "territory")


@dataclass
class Tribe:
    school: str
    rows: list[dict]

    @property
    def living(self) -> int:
        return self.rows[-1]["living"]

    @property
    def gone_at(self) -> float | None:
        alive = [index for index, row in enumerate(self.rows) if row["living"] > 0]
        last = alive[-1] + 1 if alive else 0
        return self.rows[last]["seconds"] if last < len(self.rows) else None

    def total(self, key: str) -> int:
        return sum(row[key] for row in self.rows)


@dataclass
class World:
    seed: int
    one_founder: bool
    tribes: list[Tribe]
    hunters: int
    steps: dict[str, float]
    wall: float

    @property
    def living(self) -> int:
        return sum(tribe.living for tribe in self.tribes)

    @property
    def lasting(self) -> Tribe | None:
        alive = [tribe for tribe in self.tribes if tribe.living > 0]
        return alive[0] if len(alive) == 1 else None

    @property
    def knowing_fire(self) -> float | None:
        return sum(tribe.rows[-1]["knowing"]["fire"] for tribe in self.tribes) / self.living if self.living else None


@dataclass
class Observed:
    worlds: list[World]
    unfinished: list[str]
    regions: bool


def options_of(output: Path) -> dict[str, str] | None:
    setup = output / "setup.json"
    if not setup.exists():
        return None
    world = json.loads(setup.read_text(encoding="utf-8"))["world"]
    return dict(zip(world, world[1:]))


def steps_of(directory: Path, tick_seconds: float, start: str | None) -> dict[str, float]:
    steps = {"RIVER": 0.0} if start == "river" else {}
    for event in read_jsonl(directory / "events.jsonl"):
        step = {"fire_lit": "FIRE", "crossed": "ACROSS"}.get(event["kind"])
        if event["kind"] == "built":
            step = BUILT.get(event["craft"])
        elif event["kind"] == "reached" and event["place"] == "river":
            step = "RIVER"
        if step:
            steps.setdefault(step, event["tick"] * tick_seconds)
    census = directory / "census.txt"
    cart = CART.search(census.read_text(encoding="utf-8")) if census.exists() else None
    if cart:
        steps["CART"] = float(cart[1])
    return steps


def world_of(directory: Path, wall: float, start: str | None) -> World:
    run = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    rows = read_jsonl(directory / "tribes.jsonl")
    tribes: dict[int, Tribe] = {}
    hunters = 0
    for row in rows:
        if row["role"] == "grazer":
            tribes.setdefault(row["tribe"], Tribe(row["school"], [])).rows.append(row)
        elif row["seconds"] == rows[-1]["seconds"]:
            hunters += row["living"]
    founders = [line for line in read_jsonl(directory / "lineage.jsonl")
                if line["event"] == "present" and line["role"] != "hunter"]
    return World(run["seed"], len(founders) == 1, [tribes[key] for key in sorted(tribes)], hunters,
                 steps_of(directory, run["tick_seconds"], start), wall)


def worlds_of(output: Path) -> list[World]:
    done = [run for run in read_jsonl(output / "runs.jsonl") if run["status"] == "done"]
    start = (options_of(output) or {}).get("--start")
    return [world_of(output / f"seed-{run['seed']}", run["wall_seconds"], start) for run in done]


def observed(output: Path) -> Observed:
    options = options_of(output)
    worlds = worlds_of(output)
    return Observed(worlds, [f"seed {run['seed']} ({run['status']})" for run in read_jsonl(output / "runs.jsonl")
                             if run["status"] != "done"],
                    options is None or options.get("--habitat") == "regions"
                    or any("RIVER" in world.steps for world in worlds))


def early(tribe: Tribe) -> dict[str, float]:
    rows = [row for row in tribe.rows if row["seconds"] <= EARLY_SECONDS + 1]
    minutes = sum(row["living"] for row in rows) or 1
    last = rows[-1]
    values = {key: 100 * sum(row[key] for row in rows) / minutes for key in ("births", "starved", "aged", "caught")}
    return {**values, "living": last["living"], "eaten": 100 * last["eaten"] / minutes, "energy": last["energy"],
            "fire": 100 * last["knowing"]["fire"] / last["living"] if last["living"] else 0.0,
            "diligence": last["diligence"], "territory": last["territory"]}


def table(head: list[str], rows: list[list[object]]) -> list[str]:
    return ["| " + " | ".join(head) + " |", "|" + " --- |" * len(head),
            *("| " + " | ".join(str(cell) for cell in row) + " |" for row in rows)]


def average(values: list[float], digits: int = 1) -> str:
    return f"{statistics.fmean(values):.{digits}f}" if values else ""


def overview(name: str, worlds: list[World]) -> list[object]:
    def total(key: str) -> str:
        return average([sum(tribe.total(key) for tribe in world.tribes) for world in worlds], 0)

    fire = [100 * world.knowing_fire for world in worlds if world.knowing_fire is not None]
    alive = [sum(tribe.living > 0 for tribe in world.tribes) for world in worlds]
    eaten = [sum(tribe.rows[-1]["eaten"] for tribe in world.tribes) for world in worlds]
    return [name, len(worlds), average(alive, 2), average([world.living for world in worlds]), average(eaten, 0),
            total("births"), total("starved"), total("aged"), total("caught"),
            average([world.hunters for world in worlds]), average(fire), average([world.wall for world in worlds])]


def by_minute(tribe: Tribe, minute: int) -> list[dict]:
    rows = [row for row in tribe.rows if row["seconds"] <= 60 * minute + 1]
    return rows if rows and rows[-1]["seconds"] >= 60 * minute - 1 else []


def children_per_hundred(rows: list[list[dict]]) -> float:
    return 100 * sum(row["births"] for of in rows for row in of) / (sum(of[-1]["eaten"] for of in rows) or 1)


def changes_of_lead(world: World) -> int:
    leaders: list[int] = []
    for rows in zip(*(tribe.rows for tribe in world.tribes)):
        living = [row["living"] for row in rows]
        if living.count(max(living)) == 1 and leaders[-1:] != [living.index(max(living))]:
            leaders.append(living.index(max(living)))
    return max(len(leaders) - 1, 0)


def start_report(worlds: list[World]) -> list[str]:
    schools = [tribe.school for tribe in worlds[0].tribes]
    if len(schools) < 2 or any([tribe.school for tribe in world.tribes] != schools for world in worlds):
        return []

    def told(name: str, minute: int, value: Callable[[list[list[dict]]], float]) -> list[list[object]]:
        rows = [[by_minute(tribe, minute) for tribe in world.tribes] for world in worlds]
        if not all(of for seed in rows for of in seed):
            return []
        each = [[value([of]) for of in seed] for seed in rows]
        highest = [sum(seed[at] == max(seed) and seed.count(max(seed)) == 1 for seed in each)
                   for at in range(len(schools))]
        return [[name.format(minute), *(f"{value([seed[at] for seed in rows]):.1f} ({highest[at]})"
                                        for at in range(len(schools)))]]

    lines = [row for minute in START_MINUTES for row in told(
        "Living at minute {}", minute, lambda rows: statistics.fmean(of[-1]["living"] for of in rows))]
    lines += [row for minute in FED_MINUTES for row in told(
        "Children per 100 eaten, to minute {}", minute, children_per_hundred)]
    if not lines:
        return []
    changes = ", ".join(f"{changes_of_lead(world)} on seed {world.seed}" for world in worlds)
    return ["", "How the tribes began: the mean living, and the children of all seeds together on 100 pieces eaten. "
            f"In brackets on how many of the {len(worlds)} seeds it was the highest of all.", "",
            *table(["The start", *schools], lines), "",
            f"How often another tribe became the largest, minute by minute: {changes}."]


def tribes_report(worlds: list[World]) -> list[str]:
    rows = []
    for world in worlds:
        for tribe in world.tribes:
            tens = [row for row in tribe.rows if round(row["seconds"]) % 600 == 0]
            gone = tribe.gone_at
            rows.append([world.seed, tribe.school, "" if gone is None else f"{gone / 60:.0f}",
                         " ".join(str(row["living"]) for row in tens),
                         " ".join(str(row["knowing"]["fire"]) for row in tens),
                         *(tribe.total(key) for key in ("births", "starved", "aged", "caught")),
                         tribe.rows[-1]["eaten"]])
    lines = table(["Seed", "Tribe", "Gone at min", "Living every 10 min", "Of them know fire", "Births", "Starved",
                   "Aged", "Caught", "Eaten"], rows)
    alone = [world for world in worlds if world.lasting is not None and len(world.tribes) > 1]
    if alone:
        lasted = [world.lasting.school for world in alone]
        since = [max(tribe.gone_at or 0 for tribe in world.tribes) / 60 for world in alone]
        lines += ["", f"Alone at the end on {len(alone)} of {len(worlds)} seeds, since minute "
                  f"{statistics.median(since):.0f} (median; {min(since):.0f} to {max(since):.0f}): "
                  + ", ".join(f"{school} {lasted.count(school)}" for school in sorted(set(lasted))) + "."]
    apart = []
    decided = [(early(world.lasting), [early(tribe) for tribe in world.tribes if tribe is not world.lasting])
               for world in alone]
    for key in MEASURES if decided else ():
        apart.append([key, average([one[key] for one, _ in decided], 2),
                      average([other[key] for _, others in decided for other in others], 2),
                      sum(one[key] > max(other[key] for other in others) for one, others in decided),
                      sum(one[key] < min(other[key] for other in others) for one, others in decided), len(decided)])
    if apart:
        lines += ["", "The first ten minutes. `eaten`, `births`, `starved`, `aged` and `caught` are per hundred "
                  "creature-minutes; the others are as they stood at minute ten, `fire` in percent of the tribe.", "",
                  *table(["Measure", "The tribe that lasted", "The others", "Highest of all on", "Lowest of all on",
                          "Of seeds"], apart)]
    return lines + start_report(worlds)


def steps_report(worlds: list[World], regions: bool) -> list[str]:
    steps = STEPS if regions else tuple(step for step in STEPS if step != "RIVER")
    rows: list[list[object]] = []
    for step in steps:
        reached = [world.steps[step] / 60 for world in worlds if step in world.steps]
        rows.append([step, len(reached), f"{statistics.median(reached):.1f}" if reached else ""])
    rows.append(["Died out", sum(world.living == 0 for world in worlds), ""])
    seeds = []
    for world in worlds:
        gone = world.tribes[0].gone_at
        peak = max(world.tribes[0].rows, key=lambda row: row["living"])
        seeds.append([world.seed, *(f"{world.steps[step] / 60:.1f}" if step in world.steps else "" for step in steps),
                      f"{peak['living']} at {peak['seconds'] / 60:.0f}", world.living,
                      "" if gone is None else f"{gone / 60:.0f}"])
    return [*table(["Step", f"Of {len(worlds)} seeds", "Median minute"], rows), "",
            *table(["Seed", *steps, "Most at min", "Living", "Gone at min"], seeds)]


def names_of(outputs: list[Path]) -> dict[Path, str]:
    paths = list(dict.fromkeys(Path(os.path.abspath(output)) for output in outputs))
    names: dict[Path, str] = {}
    for path in paths:
        depth = 1
        while any(other.parts[-depth:] == path.parts[-depth:] for other in paths if other != path):
            depth += 1
        names[path] = "/".join(path.parts[-depth:])
    return names


def report(outputs: list[Path]) -> str:
    found = {name: observed(output) for output, name in names_of(outputs).items()}
    lines = ["# The fates of the worlds", "",
             *table(["World", "Seeds", "Tribes", "Grazers", "Eaten", "Births", "Starved", "Aged", "Caught", "Hunters",
                     "Know fire %", "Wall s"], [overview(name, of.worlds) for name, of in found.items()])]
    for name, of in found.items():
        lines += ["", f"## {name}"]
        if of.unfinished:
            lines += ["", f"{'Not finished' if of.worlds else 'No seed finished'}: {', '.join(of.unfinished)}."]
        if of.worlds:
            one = all(world.one_founder for world in of.worlds)
            lines += ["", *(steps_report(of.worlds, of.regions) if one else tribes_report(of.worlds))]
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("outputs", nargs="+", type=Path, help="folders with a runs.jsonl, one for each world")
    options = parser.parse_args(argv)
    missing = [str(output) for output in options.outputs if not (output / "runs.jsonl").exists()]
    if missing:
        print(f"fates: no observed seeds in {', '.join(missing)}", file=sys.stderr)
        return 2
    print(report(options.outputs), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
