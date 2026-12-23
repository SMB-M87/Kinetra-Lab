#!/usr/bin/env python3
"""Keeps the preset dev-quick small (SMB-M87/Kinetra-Lab#1621). The tests named in over_budget.txt
get the label `long`, which leaves them out of dev-quick. After a complete run of a Release preset
this fails when a test that dev-quick would run took over the limit, also when it runs alone, or
when over_budget.txt or kept_quick.txt names a test that did not run. kept_quick.txt names the slow tests
that stay in dev-quick on purpose.

Usage: tools/quick/quick_budget.py --preset ci --build build-ci [--limit 0.4]

It reads the log ctest left in the build tree and runs only the slow tests again.
Exit codes: 0 within the budget; 1 a slow test or a wrong name; 2 no complete run to read.
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIST = Path(__file__).resolve().parent / "over_budget.txt"
KEPT = LIST.with_name("kept_quick.txt")
LIMIT = 0.4
ALONE = 2
NOT_RUN = "LastTestsDisabled.log"
FAILED = "LastTestsFailed.log"
NAME = re.compile(r"^\d+/\d+ Test: (.*)$")
TIME = re.compile(r"^Test time = +([0-9.]+) sec$")


def listed_names(text: str) -> list[str]:
    return [line for line in text.splitlines() if line and not line.startswith("#")]


def quick_exclude(presets: dict) -> str:
    preset = next(p for p in presets["testPresets"] if p["name"] == "dev-quick")
    return preset["filter"]["exclude"]["label"]


def times(log: str) -> dict[str, float]:
    found: dict[str, float] = {}
    name = None
    for line in log.splitlines():
        started = NAME.match(line)
        taken = TIME.match(line)
        if name is None:
            name = started.group(1) if started else None
        elif taken:
            found[name] = float(taken.group(1))
        elif line.startswith(f'"{name}" time elapsed: '):
            name = None
    return found


def tests(listing: dict) -> dict[str, tuple[int, list[str]]]:
    found = {}
    for number, test in enumerate(listing["tests"], start=1):
        labels = [p["value"] for p in test.get("properties", []) if p["name"] == "LABELS"]
        found[test["name"]] = (number, labels[0] if labels else [])
    return found


def is_quick(labels: list[str], exclude: str) -> bool:
    return not any(re.search(exclude, label) for label in labels)


def slow_tests(taken: dict[str, float], known: dict[str, tuple[int, list[str]]], exclude: str,
               limit: float, kept: list[str]) -> dict[str, float]:
    return {
        name: seconds
        for name, seconds in taken.items()
        if seconds > limit
        and name in known
        and is_quick(known[name][1], exclude)
        and name not in kept
    }


def report(slow: dict[str, float], failed: set[str], missing: list[str], limit: float) -> list[str]:
    lines = []
    if slow:
        lines.append(f"::error title=Slow quick tests::{len(slow)} tests of dev-quick take over {limit} s here, "
                     "about 3 s in Kinetra's lab job. Make them faster, or add these lines to "
                     "tools/quick/over_budget.txt under their owner:")
        lines += [f"  {seconds:6.2f} s  {name}" for name, seconds in sorted(slow.items(), key=lambda i: -i[1])]
    if failed:
        lines.append("::error title=Failed alone::These slow tests failed when they ran alone. "
                     "The time of a run that failed does not count:")
        lines += [f"  {name}" for name in sorted(failed)]
    if missing:
        lines.append("::error title=Unknown tests in tools/quick::These names did not run here. "
                     "Correct or remove them in over_budget.txt or kept_quick.txt:")
        lines += [f"  {name}" for name in missing]
    return lines


def ctest(*arguments: str) -> str:
    return subprocess.run(["ctest", *arguments], cwd=ROOT, capture_output=True, text=True, check=False).stdout


def log_text(build: Path, name: str) -> str:
    log = build / "Testing" / "Temporary" / name
    return log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""


def names_in(log: str) -> set[str]:
    return {line.split(":", 1)[1] for line in log.splitlines() if ":" in line}


def read_log(build: Path) -> dict[str, float]:
    not_run = names_in(log_text(build, NOT_RUN))
    return {name: seconds for name, seconds in times(log_text(build, "LastTest.log")).items() if name not in not_run}


def run_alone(preset: str, build: Path, numbers: list[int]) -> tuple[dict[str, float], set[str]]:
    for name in (NOT_RUN, FAILED):
        (build / "Testing" / "Temporary" / name).unlink(missing_ok=True)
    ctest("--preset", preset, "-j", "1", "-I", ",0,," + ",".join(map(str, numbers)))
    return read_log(build), names_in(log_text(build, FAILED))


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--preset", required=True)
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--limit", type=float, default=LIMIT)
    options = parser.parse_args(argv)

    taken = read_log(options.build)
    known = tests(json.loads(ctest("--preset", options.preset, "-FA", ".", "--show-only=json-v1") or '{"tests": []}'))
    if not taken or not known:
        print(f"::error title=No test run::{options.build} holds no log of a ctest run")
        return 2
    exclude = quick_exclude(json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8")))
    listed, kept = (listed_names(path.read_text(encoding="utf-8")) for path in (LIST, KEPT))
    missing = [name for name in listed + kept if name not in taken]
    slow = slow_tests(taken, known, exclude, options.limit, kept)
    failed: set[str] = set()
    for _ in range(ALONE):
        if not slow:
            break
        again, broken = run_alone(options.preset, options.build, [known[name][0] for name in slow])
        failed |= broken
        slow = {name: seconds if name in broken else min(seconds, again.get(name, seconds))
                for name, seconds in slow.items()}
        slow = {name: seconds for name, seconds in slow.items() if seconds > options.limit}
    lines = report(slow, failed & slow.keys(), missing, options.limit)
    quick = sum(1 for name in taken if name in known and is_quick(known[name][1], exclude))
    print("\n".join(lines or [f"{quick} quick tests, none over {options.limit} s; every listed test ran."]))
    return 1 if lines else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
