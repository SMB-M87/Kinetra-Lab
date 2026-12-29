#!/usr/bin/env python3
"""Runs Evo experiments described in files, and distills them into findings.

An experiment file (JSON) names a world's options, seeds and simulated seconds, and optionally a
control or a sensitivity sweep. Every run is observed as observe_seeds.py observes it, the runs of
all files share one pool of `--jobs`, and a run that two files describe alike runs once. The
findings go to `OUTPUT/findings.md` and `OUTPUT/findings.jsonl` (distill.py); each run's own files
to `OUTPUT/runs/<name>/`, with the settings it really had in `setup.json`. A new large world
(`--habitat regions`) whose options leave `--carcasses` out runs without them, whatever the
launcher's worlds have; it is the same run as one that says `--carcasses off`. A folder stands for the
experiment files in it. No two experiments of a batch may have the same name. Exit codes: 0 every run
done, 1 a run failed, ran out of time or is missing from the parts (the rest are distilled), 2 invalid
input.

Several machines can share a batch: `--part I/N` runs every N-th seed of each world, from the I-th on,
and `--gather FOLDER` runs nothing, but reads the outputs of those parts, one in each folder of FOLDER
(or a single one in FOLDER itself), and distills them as if one machine had run them all. The seeds of
a world that a part did not finish, because it was interrupted, are missing. It replaces what OUTPUT
holds of these worlds, so OUTPUT cannot be one of the parts.

Example (issue 649):
    tools/evo_observe/experiments.py --output /tmp/findings tools/evo_observe/examples/sweep.json
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field, replace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import distill  # noqa: E402
import observe_seeds  # noqa: E402

KEYS = {"name", "world", "seeds", "seconds", "control", "sweep"}
NEED_A_VALUE = {"--body-drift", "--brain-kind", "--carcasses", "--crafts", "--diligence", "--drift", "--ecology",
                "--ground", "--growth", "--habitat", "--handicap", "--hunter-count", "--hunters", "--load",
                "--load-world", "--movement", "--night", "--night-pack", "--reward", "--school", "--school-cells",
                "--seasons", "--start", "--temperament-drift"}


@dataclass(frozen=True)
class Setup:
    world: tuple[str, ...]
    seeds: tuple[int, ...]
    seconds: int


@dataclass
class Experiment:
    name: str
    setup: Setup
    control: tuple[str, Setup] | None = None
    measure: str | None = None
    variants: list[tuple[str, Setup]] = field(default_factory=list)


def vary(world: list[str], option: str, value: str | bool) -> list[str]:
    result: list[str] = []
    index = 0
    while index < len(world):
        token = world[index]
        index += 1
        if token != option:
            result.append(token)
            continue
        if index < len(world) and not world[index].startswith("--"):
            index += 1
    if value is True:
        result.append(option)
    elif value is not False:
        result += [option, str(value)]
    return result


def stated(world: tuple[str, ...]) -> list[str]:
    if "regions" not in world:
        return list(world)
    given = [value for option, value in zip(world, world[1:]) if option == "--carcasses"]
    return vary(list(world), "--carcasses", given[-1] if given else "off")


def label(option: str, value: str | bool) -> str:
    if value is True:
        return option
    if value is False:
        return f"without {option}"
    return f"{option} {value}"


def refuse_bare_options(world: list[str], where: str) -> None:
    for option, value in zip(world, [*world[1:], "--"]):
        if option in NEED_A_VALUE and value.startswith("--"):
            raise ValueError(f"{where}: {option} needs a value")


def world_of(data: object, where: str) -> list[str]:
    if not isinstance(data, list) or not all(isinstance(token, str) for token in data):
        raise ValueError(f"{where}: world is a list of option strings")
    refuse_bare_options(data, where)
    return list(data)


def load(path: Path) -> Experiment:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise ValueError(f"{path}: {error}") from error
    if not isinstance(data, dict):
        raise ValueError(f"{path}: an experiment is a JSON object")
    unknown = set(data) - KEYS
    if unknown:
        raise ValueError(f"{path}: unknown keys {sorted(unknown)}")
    name = str(data.get("name", path.stem))
    world = world_of(data.get("world", observe_seeds.DEFAULT_WORLD), str(path))
    seeds = observe_seeds.parse_seeds(str(data.get("seeds", "1-8")))
    seconds = data.get("seconds", 7200)
    if not isinstance(seconds, int) or seconds < 1:
        raise ValueError(f"{path}: seconds is a positive whole number")
    setup = Setup(tuple(world), tuple(seeds), seconds)
    experiment = Experiment(name, setup)
    if "control" in data and "sweep" in data:
        raise ValueError(f"{path}: a sweep is its own control; give either control or sweep")
    control = data.get("control")
    if isinstance(control, str):
        other = json.loads((path.parent / control).read_text(encoding="utf-8"))
        experiment.control = (str(other.get("name", Path(control).stem)),
                              Setup(tuple(world_of(other.get("world", observe_seeds.DEFAULT_WORLD), control)),
                                    setup.seeds, seconds))
    elif isinstance(control, dict):
        experiment.control = (str(control.get("name", f"{name}-control")),
                              Setup(tuple(world_of(control.get("world"), f"{path} control")), setup.seeds, seconds))
    elif control is not None:
        raise ValueError(f"{path}: control is a file name or an object with a world")
    sweep = data.get("sweep")
    if sweep is not None:
        if not isinstance(sweep, dict) or not isinstance(sweep.get("settings"), dict) or not sweep["settings"]:
            raise ValueError(f"{path}: sweep is an object with settings, each an option and a list of values")
        experiment.measure = str(sweep.get("measure", "grazers"))
        if experiment.measure not in distill.QUANTITIES:
            raise ValueError(f"{path}: measure is one of {', '.join(distill.QUANTITIES)}")
        for option, values in sweep["settings"].items():
            if not option.startswith("--") or not isinstance(values, list) or not values:
                raise ValueError(f"{path}: sweep setting {option!r} is an option with a list of values")
            for value in values:
                if not isinstance(value, (str, bool, int, float)):
                    raise ValueError(f"{path}: sweep value {value!r} of {option} is a text, number or true/false")
                text = value if isinstance(value, bool) else str(value)
                varied = vary(world, option, text)
                refuse_bare_options(varied, f"{path}: sweep")
                experiment.variants.append((label(option, text), Setup(tuple(varied), setup.seeds, seconds)))
    return experiment


def as_run(experiment: Experiment) -> Experiment:
    def run(setup: Setup) -> Setup:
        return replace(setup, world=tuple(stated(setup.world)))

    control = experiment.control and (experiment.control[0], run(experiment.control[1]))
    return replace(experiment, setup=run(experiment.setup), control=control,
                   variants=[(variant, run(setup)) for variant, setup in experiment.variants])


def slug(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "-", text).strip("-") or "run"


def directories(experiments: list[Experiment]) -> dict[Setup, str]:
    names: dict[Setup, str] = {}

    def add(setup: Setup, name: str) -> None:
        if setup in names:
            return
        candidate, count = slug(name), 1
        while candidate in names.values():
            count += 1
            candidate = f"{slug(name)}-{count}"
        names[setup] = candidate

    for experiment in experiments:
        add(experiment.setup, experiment.name)
        if experiment.control:
            add(experiment.control[1], experiment.control[0])
        for variant, setup in experiment.variants:
            add(setup, f"{experiment.name}.{variant}")
    return names


def findings_of(experiments: list[Experiment], measured: dict[Setup, dict[str, list[float]]]) -> list[distill.Finding]:
    findings: list[distill.Finding] = []
    for experiment in experiments:
        values = measured[experiment.setup]
        if experiment.variants:
            for quantity in distill.QUANTITIES:
                findings.append(distill.Finding(experiment.name, quantity, values[quantity], setting="base"))
            swept = [distill.Finding(experiment.name, quantity, measured[setup][quantity], control="base",
                                     control_values=values[quantity], setting=variant)
                     for variant, setup in experiment.variants for quantity in distill.QUANTITIES]
            distill.rank_sweep(swept, experiment.measure or "grazers")
            findings += swept
            continue
        for quantity in distill.QUANTITIES:
            if experiment.control:
                name, control = experiment.control
                findings.append(distill.Finding(experiment.name, quantity, values[quantity], control=name,
                                                control_values=measured[control][quantity]))
            else:
                findings.append(distill.Finding(experiment.name, quantity, values[quantity]))
    return findings


def files_of(paths: list[Path]) -> list[Path]:
    files: list[Path] = []
    for path in paths:
        found = sorted(path.glob("*.json")) if path.is_dir() else [path]
        if not found:
            raise ValueError(f"{path}: no experiment files in this folder")
        files += found
    return files


def refuse_repeated_names(files: list[Path], experiments: list[Experiment]) -> None:
    named: dict[str, Path] = {}
    for file, experiment in zip(files, experiments):
        if experiment.name in named:
            raise ValueError(f"{named[experiment.name]} and {file} are both named {experiment.name!r}, and the "
                             "findings tell experiments apart by name; run them in two batches")
        named[experiment.name] = file


def with_seconds(experiment: Experiment, seconds: int) -> Experiment:
    control = experiment.control and (experiment.control[0], replace(experiment.control[1], seconds=seconds))
    return replace(experiment, setup=replace(experiment.setup, seconds=seconds), control=control,
                   variants=[(variant, replace(setup, seconds=seconds)) for variant, setup in experiment.variants])


def parse_part(text: str) -> tuple[int, int]:
    match = re.fullmatch(r"([1-9]\d*)/([1-9]\d*)", text)
    if not match or int(match[1]) > int(match[2]):
        raise ValueError(f"--part is I/N with I from 1 to N, not {text!r}")
    return int(match[1]), int(match[2])


def seeds_of(setup: Setup, part: tuple[int, int]) -> tuple[int, ...]:
    return setup.seeds[part[0] - 1::part[1]]


def gather(names: dict[Setup, str], parts: Path, runs_root: Path) -> dict[Setup, list[observe_seeds.Run]]:
    roots = sorted(path / "runs" for path in parts.iterdir() if path.name != "runs" and (path / "runs").is_dir())
    if not roots and (parts / "runs").is_dir():
        roots = [parts / "runs"]
    if not roots:
        raise ValueError(f"{parts}: no folder in it holds the runs of a part")
    if runs_root.resolve() in (root.resolve() for root in roots):
        raise ValueError(f"{runs_root}: the output cannot be one of the parts")
    gathered: dict[Setup, list[observe_seeds.Run]] = {}
    played: dict[Path, Path] = {}
    for setup, name in names.items():
        found: dict[int, observe_seeds.Run] = {}
        for directory in (root / name for root in roots):
            if not (directory / "setup.json").exists() or not (directory / "runs.jsonl").exists():
                continue
            ran = json.loads((directory / "setup.json").read_text(encoding="utf-8"))
            if (ran["world"], ran["seconds"]) != (list(setup.world), setup.seconds):
                raise ValueError(f"{directory}: another world or length than the experiment files say")
            for row in distill.read_jsonl(directory / "runs.jsonl"):
                if row["seed"] in found:
                    raise ValueError(f"{directory}: seed {row['seed']} is in another part too")
                found[row["seed"]] = observe_seeds.Run(row["seed"], row["status"], row["wall_seconds"],
                                                       row["returncode"])
                played[runs_root / name / f"seed-{row['seed']}"] = directory / f"seed-{row['seed']}"
        gathered[setup] = [found.get(seed) or observe_seeds.Run(seed, "missing", 0.0, None) for seed in setup.seeds]
    for name in names.values():
        if (runs_root / name).exists():
            shutil.rmtree(runs_root / name)
        (runs_root / name).mkdir(parents=True)
    for target, source in played.items():
        shutil.copytree(source, target)
    return gathered


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=observe_seeds.DEFAULT_PROGRAM, help="kinetra_evo to run")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1, help="runs at once (default: every core)")
    parser.add_argument("--limit", type=float, default=3600, help="wall seconds a run may take (default 3600)")
    parser.add_argument("--output", type=Path, required=True, help="directory for the runs and the findings")
    parser.add_argument("--seconds", type=int, help="simulated seconds of every run, instead of the files' own")
    parser.add_argument("--part", default="1/1", metavar="I/N", help="run only the I-th of N parts of the seeds")
    parser.add_argument("--gather", type=Path, metavar="FOLDER", help="run nothing; read the parts in this folder")
    parser.add_argument("experiments", nargs="+", type=Path, help="experiment files (JSON), or folders of them")
    options = parser.parse_args(arguments)
    try:
        part = parse_part(options.part)
        files = files_of(options.experiments)
        experiments = [as_run(load(path)) for path in files]
        refuse_repeated_names(files, experiments)
    except (ValueError, OSError, json.JSONDecodeError) as error:
        print(f"experiments: {error}", file=sys.stderr)
        return 2
    if options.jobs < 1 or options.limit <= 0 or (options.seconds is not None and options.seconds < 1):
        print("experiments: --jobs, --limit and --seconds must be positive", file=sys.stderr)
        return 2
    if options.seconds is not None:
        experiments = [with_seconds(experiment, options.seconds) for experiment in experiments]
    if options.gather is None and not options.program.is_file():
        print(f"experiments: no program at {options.program}; build kinetra_evo with the release preset",
              file=sys.stderr)
        return 2
    names = directories(experiments)
    runs_root = options.output / "runs"
    if options.gather is not None:
        try:
            ran = gather(names, options.gather, runs_root)
        except (ValueError, OSError, KeyError) as error:
            print(f"experiments: {error}", file=sys.stderr)
            return 2
    else:
        work = [(setup, seed) for setup in names for seed in seeds_of(setup, part)]
        with ThreadPoolExecutor(max_workers=options.jobs) as pool:
            done = list(pool.map(lambda item: observe_seeds.run_seed(
                options.program, item[1], item[0].seconds, list(item[0].world), runs_root / names[item[0]],
                options.limit), work))
        ran = {setup: [run for (of, _), run in zip(work, done) if of == setup] for setup in names}
    failed = []
    measured: dict[Setup, dict[str, list[float]]] = {}
    for setup, name in names.items():
        runs = ran[setup]
        directory = runs_root / name
        directory.mkdir(parents=True, exist_ok=True)
        observe_seeds.write_summary(directory, runs)
        observe_seeds.write_setup(directory, list(setup.world), [run.seed for run in runs], setup.seconds)
        measured[setup] = distill.read_observation(directory)
        failed += [(name, run) for run in runs if run.status != "done"]
    sweeps = {experiment.name: experiment.measure for experiment in experiments if experiment.measure}
    distill.write_findings(options.output, findings_of(experiments, measured), sweeps)
    print((options.output / "findings.md").read_text(encoding="utf-8"), end="")
    for name, run in failed:
        print(f"experiments: {name} seed {run.seed} {run.status}; see "
              f"{runs_root / name / f'seed-{run.seed}' / 'census.txt'}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
