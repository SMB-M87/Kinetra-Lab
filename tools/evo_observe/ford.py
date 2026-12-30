#!/usr/bin/env python3
"""Then and now on the river map: whether a later generation walks to the ford more directly (issue 1119).

Reads the seeds that `observe_seeds.py` wrote, each run with `--habitat river --one-founder --settle`,
and their `trips.jsonl`: one line per trip of a grazer from its camp, or its birth, to the first
stone it picked up on the far bank. A trip's directness is the shortest walk through a ford divided
by the length it walked, from 0 to 1. Per seed it compares "then", the earliest generation with at
least `--least` trips, with "now", the latest such generation: the median directness, the median
seconds and the share of trips through the narrow ford. A seed has learned the ford when now's
directness is at least `--factor` times then's and most of now's trips take the narrow ford.
A last line that a stopped seed left half written does not count, its whole lines do. Standard
library only; it reads, it runs nothing.

The generation alone does not separate those who can know the way from those who cannot, so it also
compares a line's trips before its camp knew a ford with those after (issue 1138). The camp knows one
from the first `crossed` event of its tribe in `events.jsonl`, in the control too, where nobody can
use it. A trip that was under way at that moment belongs to neither. The same factor and the same
share of the narrow ford decide whether a line learned it. A knower's trip has two parts: the walk
before it set out for the ford, on which it ate, and the walk from there; both are reported. A
grazer sets out when the ford becomes its goal, and turns back when something else does; after a
turn-back the last time it set out counts.
The trips before are few, and only the lucky ones arrive, so a line is a poor measure of itself:
`--control` also pairs the trips after with the control's by seed, in the same sign test.

With `--control`, the same seeds run with `--no-across`, it decides instead whether THEN AND NOW may
be drawn on the river of the large world (issue 1205), by four rules whose thresholds are fixed in
this file. "Then" is the first 8 grazers born in generation 1, at least 3, each scored by its first
trip's directness, or 0 when that life never reached the stone. "Now" is the first 8 trips of the
latest later generation with at least 3 trips. A group's score is its median. The deciding rule
pairs now with the control's now by seed, in a one-sided sign test. The figures under the table
decide nothing. Run it on the meadow start's directories for the same figures there.

    tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output OUT \
        -- --graduates --settle --one-founder --habitat river
    tools/evo_observe/ford.py OUT

The large world, for `--control`, without the carcasses it has by default, as when the thresholds
were fixed:

    tools/evo_observe/observe_seeds.py --seeds 1-150 --seconds 600 --output RUN \
        -- --graduates --settle --one-founder --habitat regions --start river --carcasses off
    tools/evo_observe/observe_seeds.py --seeds 1-150 --seconds 600 --output CONTROL \
        -- --graduates --settle --one-founder --habitat regions --start river --carcasses off --no-across
    tools/evo_observe/ford.py RUN --control CONTROL
"""

from __future__ import annotations

import argparse
import json
import math
import statistics
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from pace import pace_of, read_jsonl  # noqa: E402

LEAST_TRIPS = 3
FACTOR = 1.5

PLANNED_SEEDS = 150
GROUP_LEAST = 3
GROUP_MOST = 8
THEN_GENERATION = 1
LEAST_PICTURES = 75
TIMES_THEN = 1.5
LEAST_SHARE_DIFFERING = 0.80
LEAST_NOW = 0.70
LEAST_GAIN = 0.10
BELOW_P = 0.01
LEAST_PAIRS = 40
ENDS_OF_A_LINE = 5
ROUNDING = 1e-9


@dataclass
class Trip:
    walker: int
    generation: int
    seconds: float
    directness: float
    narrow: bool
    knew: bool
    tribe: int = 0
    start_tick: int = 0
    end_tick: int = 0
    turns: int = 0
    share_before: float | None = None
    straight: float | None = None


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
    before: list[Trip] = field(default_factory=list)
    after: list[Trip] = field(default_factory=list)

    def learned(self, factor: float) -> bool:
        if self.then is None or self.now is None or self.now.generation == self.then.generation:
            return False
        return better(self.then, self.now, factor)

    def learned_from_the_camp(self, factor: float, least: int) -> bool:
        if not self.compares_the_camp(least):
            return False
        return better(Group(0, self.before), Group(0, self.after), factor)

    def compares_the_camp(self, least: int) -> bool:
        return min(len(self.before), len(self.after)) >= max(least, 1)


def better(first: Group, second: Group, factor: float) -> bool:
    return at_least(second.directness, factor * first.directness) and second.narrow > 0.5


def share_of(shortest: float, walked: float) -> float:
    return min(1.0, shortest / walked) if walked > 0 else 1.0


def trip_of(line: dict, tick_seconds: float) -> Trip:
    walked = float(line["walked"])
    set_out = line.get("set_out_walked")
    return Trip(
        walker=int(line["id"]),
        generation=int(line["generation"]),
        seconds=(int(line["end_tick"]) - int(line["start_tick"])) * tick_seconds,
        directness=share_of(float(line["shortest"]), walked),
        narrow=line["ford"] == "narrow",
        knew=bool(line.get("knew", False)),
        tribe=int(line.get("tribe", 0)),
        start_tick=int(line["start_tick"]),
        end_tick=int(line["end_tick"]),
        turns=int(line.get("turns", 0)),
        share_before=None if set_out is None or walked <= 0 else float(set_out) / walked,
        straight=None if set_out is None else share_of(float(line["set_out_shortest"]), walked - float(set_out)),
    )


def first_crossings(events: list[dict]) -> dict[int, int]:
    first: dict[int, int] = {}
    for event in events:
        if event.get("kind") == "crossed":
            first[event["tribe"]] = min(event["tick"], first.get(event["tribe"], event["tick"]))
    return first


def around_the_crossing(seed_dir: Path, trips: list[Trip]) -> tuple[list[Trip], list[Trip]]:
    crossings = first_crossings(read_jsonl(seed_dir / "events.jsonl"))
    before = [trip for trip in trips if trip.tribe not in crossings or trip.end_tick <= crossings[trip.tribe]]
    after = [trip for trip in trips if trip.tribe in crossings and trip.start_tick >= crossings[trip.tribe]]
    return before, after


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
    found.before, found.after = around_the_crossing(seed_dir, found.trips)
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


def trips_line(name: str, trips: list[Trip]) -> str:
    if not trips:
        return f"- {name}: 0"
    return (f"- {name}: {len(trips)}, directness {statistics.median(trip.directness for trip in trips):.2f}, "
            f"{statistics.median(trip.seconds for trip in trips):.0f} s, "
            f"{sum(trip.narrow for trip in trips) / len(trips):.0%} narrow")


def camp_lines(found: list[Seed], factor: float, least: int) -> list[str]:
    before = [trip for seed in found for trip in seed.before]
    after = [trip for seed in found for trip in seed.after]
    under_way = sum(len(seed.trips) for seed in found) - len(before) - len(after)
    lines = [
        trips_line("Trips before the camp knew a ford", before),
        trips_line("Trips after the camp knew a ford", after),
        f"- Trips under way when the camp came to know it, in neither: {under_way}",
    ]
    set_out = [trip for trip in after if trip.straight is not None]
    if set_out:
        shares = statistics.median(trip.share_before for trip in set_out if trip.share_before is not None)
        lines.append(f"- Of those after, {len(set_out)} set out for the ford: {shares:.0%} of the walk came before the "
                     f"last time they did, directness from there {statistics.median(trip.straight for trip in set_out):.2f}")
    turns = sum(trip.turns for trip in after)
    if turns:
        lines.append(f"- On the way to the ford, the trips after turned back {turns} times "
                     f"({sum(trip.turns > 0 for trip in after)} of {len(after)} trips); "
                     "trips that never reached the stone are not in these files")
    compared = [seed for seed in found if seed.compares_the_camp(least)]
    learned = sum(seed.learned_from_the_camp(factor, least) for seed in compared)
    lines.append(f"- Learned the ford from the camp (after ≥ {factor:g} × before, most of after through the narrow "
                 f"ford): {learned} of the {len(compared)} seeds with at least {least} trips on both sides")
    return lines


def report(found: list[Seed], factor: float = FACTOR, least: int = LEAST_TRIPS) -> str:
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
            lines.append(trips_line(f"Trips by grazers who {'knew' if knew else 'did not know'} ACROSS", chosen))
    lines += camp_lines(found, factor, least)
    return "\n".join(lines)


@dataclass
class Family:
    seed: int
    then: float | None
    now: float | None
    trips: list[Trip]
    now_trips: list[Trip]
    died_out: bool
    after: list[Trip] = field(default_factory=list)

    @property
    def pictured(self) -> bool:
        return self.then is not None and self.now is not None

    @property
    def differs(self) -> bool:
        return self.pictured and self.now > 0 and at_least(self.now, TIMES_THEN * self.then)


@dataclass
class Rule:
    name: str
    measured: str
    needed: str
    met: bool


def at_least(value: float, threshold: float) -> bool:
    return value >= threshold - ROUNDING


def score(trails: list[float]) -> float | None:
    return statistics.median(trails) if len(trails) >= GROUP_LEAST else None


def first_lives(born: list[int], trips: list[Trip]) -> list[float]:
    first: dict[int, float] = {}
    for trip in trips:
        first.setdefault(trip.walker, trip.directness)
    return [first.get(walker, 0.0) for walker in born[:GROUP_MOST]]


def latest_trips(trips: list[Trip]) -> list[Trip]:
    by_generation: dict[int, list[Trip]] = {}
    for trip in trips:
        if trip.generation > THEN_GENERATION:
            by_generation.setdefault(trip.generation, []).append(trip)
    enough = [generation for generation, made in by_generation.items() if len(made) >= GROUP_LEAST]
    return by_generation[max(enough)][:GROUP_MOST] if enough else []


def family_of(seed_dir: Path, seed: int) -> Family:
    run = json.loads((seed_dir / "run.json").read_text(encoding="utf-8"))
    lineage = read_jsonl(seed_dir / "lineage.jsonl")
    hunters = {line["id"] for line in lineage if line.get("role") == "hunter"}
    born = [line["id"] for line in lineage
            if line["event"] == "born" and line["generation"] == THEN_GENERATION and line["id"] not in hunters]
    trips = [trip_of(line, float(run["tick_seconds"])) for line in read_jsonl(seed_dir / "trips.jsonl")
             if line["id"] not in hunters]
    now_trips = latest_trips(trips)
    return Family(
        seed=seed,
        then=score(first_lives(born, trips)),
        now=score([trip.directness for trip in now_trips]),
        trips=trips,
        now_trips=now_trips,
        died_out=pace_of(seed_dir, seed).died_out is not None,
        after=around_the_crossing(seed_dir, trips)[1],
    )


def families(output: Path) -> list[Family]:
    found = [family_of(seed_dir, int(seed_dir.name.removeprefix("seed-")))
             for seed_dir in output.glob("seed-*") if (seed_dir / "run.json").exists()]
    return sorted(found, key=lambda family: family.seed)


def sign_test(higher: int, pairs: int) -> float:
    return sum(math.comb(pairs, count) for count in range(higher, pairs + 1)) / 2**pairs


def gains(found: list[Family], control: list[Family]) -> list[float]:
    without = {family.seed: family.now for family in control if family.now is not None}
    return [family.now - without[family.seed] for family in found
            if family.now is not None and family.seed in without]


def camp_gain(found: list[Family], control: list[Family]) -> str:
    without = {family.seed: score([trip.directness for trip in family.after]) for family in control}
    paired = [score([trip.directness for trip in family.after]) - without[family.seed] for family in found
              if len(family.after) >= GROUP_LEAST and without.get(family.seed) is not None]
    untied = [difference for difference in paired if abs(difference) > ROUNDING]
    higher = sum(difference > 0 for difference in untied)
    return (f"- After the camp knew a ford, over {len(paired)} seeds with at least {GROUP_LEAST} such trips in both: "
            f"median gain in directness {number(middle(paired), '+.3f')}, higher on {higher} of {len(untied)} pairs, "
            f"p = {sign_test(higher, len(untied)):.4f}")


def judge(found: list[Family], control: list[Family]) -> list[Rule]:
    pictured = [family for family in found if family.pictured]
    differing = sum(family.differs for family in pictured)
    share = differing / len(pictured) if pictured else 0.0
    now = statistics.median(family.now for family in pictured) if pictured else None
    paired = gains(found, control)
    gain = statistics.median(paired) if paired else None
    untied = [difference for difference in paired if abs(difference) > ROUNDING]
    higher = sum(difference > 0 for difference in untied)
    chance = sign_test(higher, len(untied))
    learned = len(untied) >= LEAST_PAIRS and at_least(gain, LEAST_GAIN) and chance < BELOW_P
    return [
        Rule("1. There is a picture", f"{len(pictured)} of {len(found)} seeds",
             f"at least {LEAST_PICTURES} of {PLANNED_SEEDS}", len(pictured) >= LEAST_PICTURES),
        Rule("2. It differs", f"{differing} of {len(pictured)} seeds, {share:.1%}",
             f"now at least {TIMES_THEN:g} × then on {LEAST_SHARE_DIFFERING:.0%}",
             bool(pictured) and at_least(share, LEAST_SHARE_DIFFERING)),
        Rule("3. It looks straight", f"median now {number(now)}", f"at least {LEAST_NOW:.2f}",
             now is not None and at_least(now, LEAST_NOW)),
        Rule("4. It is learned", f"median gain {number(gain, '+.3f')}; higher on {higher} of {len(untied)} pairs, "
             f"{len(paired) - len(untied)} ties left out, p = {chance:.4f}",
             f"gain at least {LEAST_GAIN:.2f}, p < {BELOW_P:g}, at least {LEAST_PAIRS} pairs", learned),
    ]


def number(value: float | None, form: str = ".3f") -> str:
    return "—" if value is None else format(value, form)


def middle(values: list[float]) -> float | None:
    return statistics.median(values) if values else None


def figures(name: str, found: list[Family]) -> list[str]:
    now_trips = [trip for family in found for trip in family.now_trips]
    narrow = f"{sum(trip.narrow for trip in now_trips) / len(now_trips):.0%}" if now_trips else "—"
    long = [[trip.directness for trip in family.trips] for family in found
            if len(family.trips) >= 2 * ENDS_OF_A_LINE]
    first = middle([statistics.median(trips[:ENDS_OF_A_LINE]) for trips in long])
    last = middle([statistics.median(trips[-ENDS_OF_A_LINE:]) for trips in long])
    return [
        f"- {name}: median then {number(middle([family.then for family in found if family.then is not None]))}, "
        f"now {number(middle([family.now for family in found if family.now is not None]))}; "
        f"{sum(len(family.trips) for family in found)} trips on "
        f"{sum(bool(family.trips) for family in found)} of {len(found)} seeds",
        f"- {name}: now's trips through the narrow ford {narrow}; lines that died out "
        f"{sum(family.died_out for family in found)} of {len(found)}",
        f"- {name}: a line's first {ENDS_OF_A_LINE} trips {number(first)}, its last {ENDS_OF_A_LINE} "
        f"{number(last)}, over {len(long)} lines with at least {2 * ENDS_OF_A_LINE} trips",
    ]


def verdict(found: list[Family], control: list[Family]) -> str:
    rules = judge(found, control)
    lines = ["| Rule | Measured | Needed | Met |", "| --- | --- | --- | --- |"]
    lines += [f"| {rule.name} | {rule.measured} | {rule.needed} | {'met' if rule.met else 'not met'} |"
              for rule in rules]
    held = sum(rule.met for rule in rules)
    lines += ["", f"{held} of {len(rules)} rules met: "
              + ("THEN AND NOW may be drawn." if held == len(rules) else "THEN AND NOW is not drawn."), ""]
    seeds_of_control = {family.seed for family in control}
    unmatched = [str(family.seed) for family in found if family.seed not in seeds_of_control]
    if unmatched:
        lines += [f"Seeds without a control run, left out of rule 4: {', '.join(unmatched)}", ""]
    lines += ["Reported, not deciding:", ""]
    lines += figures("Run", found) + figures("Control", control) + [camp_gain(found, control)]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="the --output of observe_seeds.py")
    parser.add_argument("--control", type=Path, help="the same seeds with --no-across; decides by the fixed rules")
    parser.add_argument("--least", type=int, help=f"trips a generation needs to be compared (default {LEAST_TRIPS})")
    parser.add_argument("--factor", type=float, help=f"how much more direct now must be (default {FACTOR:g})")
    arguments = parser.parse_args(argv)
    if arguments.control is not None:
        if arguments.least is not None or arguments.factor is not None:
            parser.error("--control decides by fixed thresholds; leave out --least and --factor")
        found, control = families(arguments.output), families(arguments.control)
        for output, observed in ((arguments.output, found), (arguments.control, control)):
            if not observed:
                print(f"No observed seeds in {output}", file=sys.stderr)
                return 2
        print(verdict(found, control))
        return 0
    least = LEAST_TRIPS if arguments.least is None else arguments.least
    found = seeds(arguments.output, least)
    if not found:
        print(f"No observed seeds in {arguments.output}", file=sys.stderr)
        return 2
    print(report(found, FACTOR if arguments.factor is None else arguments.factor, least))
    return 0


if __name__ == "__main__":
    sys.exit(main())
