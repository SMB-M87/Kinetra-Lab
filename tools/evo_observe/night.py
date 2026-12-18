#!/usr/bin/env python3
"""Night and day for one line: what each night costs a line founded by one grazer (issue 1048).

Reads the seeds that `observe_seeds.py` wrote, each run with `--one-founder --settle --night on`
(or `--night unsheltered`, where no fire or hut keeps the hunters off), and prints per seed when
FIRE and HUT came, and per night whether a fire burned at nightfall, the grazers living at
nightfall, those the hunters caught that night, and those living at dawn; then how the seeds
fared together. Standard library only; it reads, it runs nothing.

    tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output OUT \
        -- --graduates --settle --one-founder --night on
    tools/evo_observe/night.py OUT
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

from pace import DEADLINE_SECONDS, Pace, pace_of, read_jsonl  # noqa: E402


@dataclass
class Night:
    # Seconds at nightfall and at dawn.
    falls: float
    dawn: float
    # Whether a fire burned at nightfall, the hunters that came, the grazers living then and at
    # dawn, and the grazers born and caught in between.
    fire: bool = False
    hunters: int = 0
    at_dusk: int = 0
    born: int = 0
    caught: int = 0
    at_dawn: int = 0

    def share_lost(self) -> float | None:
        """The hunters' share of every grazer that lived that night, those born in it too."""
        lived = self.at_dusk + self.born
        return self.caught / lived if lived else None


@dataclass
class Seed:
    pace: Pace
    sheltered: bool
    nights: list[Night] = field(default_factory=list)


def nights_of(run: dict, seconds: float) -> list[tuple[float, float]]:
    """The nights of a run of `seconds`: (nightfall, dawn) for each night that fell in it."""
    if not run.get("night"):
        return []
    day, night = float(run["day_seconds"]), float(run["night_seconds"])
    found, start = [], day
    while start < seconds - 1e-9:
        found.append((start, start + night))
        start += day + night
    return found


def seed_of(seed_dir: Path, seed: int) -> Seed:
    run = json.loads((seed_dir / "run.json").read_text(encoding="utf-8"))
    tick = float(run["tick_seconds"])
    pace = pace_of(seed_dir, seed)
    lines = read_jsonl(seed_dir / "lineage.jsonl")
    events = sorted(read_jsonl(seed_dir / "events.jsonl"), key=lambda event: event["tick"])
    hunters = {line["id"] for line in lines if line.get("role") == "hunter"}
    grazers = sorted((line for line in lines if line["id"] not in hunters), key=lambda line: line["tick"])
    last_tick = max([line["tick"] for line in lines] + [0])
    result = Seed(pace=pace, sheltered=bool(run.get("night_shelter", True)))

    def living_at(seconds: float) -> int:
        # The line as it stands once every tick before `seconds` is whole.
        living = 0
        for line in grazers:
            if line["tick"] * tick >= seconds - 1e-9:
                break
            living += 1 if line["event"] in ("present", "born", "founded") else -1 if line["event"] == "died" else 0
        return living

    def fire_at(seconds: float) -> bool:
        burning = 0
        for event in events:
            if event["tick"] * tick >= seconds - 1e-9:
                break
            burning += {"fire_lit": 1, "fire_out": -1}.get(event.get("kind"), 0)
        return burning > 0

    for falls, dawn in nights_of(run, (last_tick + 1) * tick):
        night = Night(falls=falls, dawn=dawn, fire=fire_at(falls), at_dusk=living_at(falls), at_dawn=living_at(dawn))
        during = [line for line in grazers if falls - 1e-9 <= line["tick"] * tick < dawn - 1e-9]
        night.born = sum(1 for line in during if line["event"] == "born")
        night.hunters = sum(
            1
            for line in lines
            if line.get("role") == "hunter" and line["event"] in ("founded", "born")
            and falls - 1e-9 <= line["tick"] * tick < dawn - 1e-9
        )
        night.caught = sum(1 for line in during if line["event"] == "died" and line.get("cause") == "caught")
        result.nights.append(night)
    return result


def seeds(output: Path) -> list[Seed]:
    found = []
    for seed_dir in output.glob("seed-*"):
        if (seed_dir / "run.json").exists():
            found.append(seed_of(seed_dir, int(seed_dir.name.removeprefix("seed-"))))
    return sorted(found, key=lambda seed: seed.pace.seed)


def step(pace: Pace, name: str) -> str:
    return f"{pace.steps[name][0]:.0f} s" if name in pace.steps else "—"


def night_cell(night: Night | None) -> str:
    if night is None:
        return "—"
    fire = "fire" if night.fire else "no fire"
    return f"{fire}, {night.hunters} hunters: {night.at_dusk} at dusk, {night.caught} caught, {night.at_dawn} at dawn"


def report(found: list[Seed]) -> str:
    count = max([len(seed.nights) for seed in found] + [0])
    header = ["Seed", "FIRE", "HUT"] + [f"Night {index + 1}" for index in range(count)] + ["End"]
    rows = ["| " + " | ".join(header) + " |", "| " + " | ".join("---" for _ in header) + " |"]
    for seed in found:
        nights = [seed.nights[index] if index < len(seed.nights) else None for index in range(count)]
        end = (
            f"died out at {seed.pace.died_out:.0f} s"
            if seed.pace.died_out is not None
            else f"{seed.pace.living} living, gen {seed.pace.max_generation}"
        )
        cells = [str(seed.pace.seed), step(seed.pace, "FIRE"), step(seed.pace, "HUT")]
        rows.append("| " + " | ".join(cells + [night_cell(night) for night in nights] + [end]) + " |")
    lines = ["\n".join(rows), ""]
    if not found:
        return "No seeds found.\n"
    first = [seed.nights[0] for seed in found if seed.nights]
    night_one = first[0].falls if first else None
    fire = sum(1 for seed in found if night_one is not None and seed.pace.steps.get("FIRE", (1e18,))[0] <= night_one)
    hut = sum(1 for seed in found if seed.pace.steps.get("HUT", (1e18,))[0] <= DEADLINE_SECONDS)
    died = [seed for seed in found if seed.pace.died_out is not None]
    lines.append(f"- FIRE before the first night: {fire} of {len(found)}")
    lines.append(f"- HUT by {DEADLINE_SECONDS:.0f} s: {hut} of {len(found)}")
    lines.append(
        f"- Died out: {len(died)} of {len(found)}"
        + (": " + ", ".join(f"seed {seed.pace.seed} at {seed.pace.died_out:.0f} s" for seed in died) if died else "")
    )
    for index in range(count):
        for burning in (True, False):
            shares = [
                share
                for seed in found
                if index < len(seed.nights) and seed.nights[index].fire == burning
                for share in [seed.nights[index].share_lost()]
                if share is not None
            ]
            if shares:
                lines.append(
                    f"- Night {index + 1}, {'a fire burning' if burning else 'no fire'} at nightfall: {len(shares)} "
                    f"seeds, the hunters caught {min(shares):.0%} to {max(shares):.0%} of the grazers that lived that "
                    f"night (median {statistics.median(shares):.0%})"
                )
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("output", type=Path, help="the --output directory of observe_seeds.py")
    arguments = parser.parse_args(argv)
    if not arguments.output.is_dir():
        print(f"No such directory: {arguments.output}", file=sys.stderr)
        return 2
    print(report(seeds(arguments.output)), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
