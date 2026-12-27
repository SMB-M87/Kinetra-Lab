#!/usr/bin/env python3
"""Keeps the preset dev-quick small (SMB-M87/Kinetra-Lab#1621). The tests named in over_budget.txt
get the label `long`, which leaves them out of dev-quick. After a complete run of a Release preset
this fails when a test that dev-quick would run took over the limit, also when it runs alone, or
when over_budget.txt or kept_quick.txt names a test that did not run. kept_quick.txt names the slow tests
that stay in dev-quick on purpose. With --slow-only-warns, which CI passes on main and in manual runs, a
slow test gives a warning and lines in the step summary; a wrong name still fails. With --part 1/2
the results are those of `ctest -I 1,,2`: a name counts as missing when that half should have run it, or
when the preset has no such test.

Usage: tools/quick/quick_budget.py --preset ci --results build-ci/ctest.xml [--limit 0.4]
           [--part 1/2] [--slow-only-warns]

It reads the JUnit file that the preset writes and runs only the slow tests again.
Exit codes: 0 within the budget, or only warnings; 1 a slow test or a wrong name; 2 no complete run to read.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[2]
LIST = Path(__file__).resolve().parent / "over_budget.txt"
KEPT = LIST.with_name("kept_quick.txt")
LIMIT = 0.4
ALONE = 2
PASSED = "run"
RAN = (PASSED, "fail")


class Result(NamedTuple):
    status: str
    seconds: float
    labels: list[str]


class Finding(NamedTuple):
    level: str
    title: str
    text: str
    rows: list[str]


def listed_names(text: str) -> list[str]:
    return [line for line in text.splitlines() if line and not line.startswith("#")]


def quick_exclude(presets: dict) -> str:
    preset = next(p for p in presets["testPresets"] if p["name"] == "dev-quick")
    return preset["filter"]["exclude"]["label"]


def read_results(file: Path) -> dict[str, Result]:
    found = {}
    for case in ElementTree.parse(file).iter("testcase") if file.is_file() else ():
        labels = [p.get("value", "").split(";") for p in case.iter("property") if p.get("name") == "cmake_labels"]
        found[case.get("name")] = Result(case.get("status"), float(case.get("time")), labels[0] if labels else [])
    return found


def is_quick(labels: list[str], exclude: str) -> bool:
    return not any(re.search(exclude, label) for label in labels)


def slow_tests(ran: dict[str, Result], exclude: str, limit: float, kept: list[str]) -> dict[str, float]:
    return {
        name: result.seconds
        for name, result in ran.items()
        if result.seconds > limit and is_quick(result.labels, exclude) and name not in kept
    }


def report(slow: dict[str, float], failed: set[str], missing: list[str], limit: float,
           slow_level: str = "error") -> list[Finding]:
    findings = []
    if slow:
        findings.append(Finding(
            slow_level, "Slow quick tests",
            f"{len(slow)} tests of dev-quick take over {limit} s here, about 3 s in Kinetra's lab job. "
            "Make them faster, or add these lines to tools/quick/over_budget.txt under their owner:",
            [f"  {seconds:6.2f} s  {name}" for name, seconds in sorted(slow.items(), key=lambda i: -i[1])]))
    if failed:
        findings.append(Finding(
            slow_level, "Failed alone",
            "These slow tests failed or were skipped when they ran alone. The time of such a run does not count:",
            [f"  {name}" for name in sorted(failed)]))
    if missing:
        findings.append(Finding(
            "error", "Unknown tests in tools/quick",
            "These names did not run here. Correct or remove them in over_budget.txt or kept_quick.txt:",
            [f"  {name}" for name in missing]))
    return findings


def summary(findings: list[Finding]) -> str:
    return "".join("\n".join([f"{f.title}: {f.text}", "", "```text", *f.rows, "```", "", ""]) for f in findings)


def ctest(*arguments: str) -> str:
    return subprocess.run(["ctest", *arguments], cwd=ROOT, capture_output=True, text=True, check=False).stdout


def numbers(preset: str, alone: Path) -> dict[str, int]:
    listing = json.loads(ctest("--preset", preset, "--output-junit", str(alone), "-FA", ".", "--show-only=json-v1"))
    return {test["name"]: number for number, test in enumerate(listing["tests"], start=1)}


def part_of(text: str) -> tuple[int, int]:
    found = re.fullmatch(r"([1-9]\d*)/([1-9]\d*)", text)
    if not found or int(found[1]) > int(found[2]):
        raise argparse.ArgumentTypeError(f"{text!r} is no part such as 1/2")
    return int(found[1]), int(found[2])


def in_part(number: int, part: tuple[int, int]) -> bool:
    return number % part[1] == part[0] % part[1]


def run_alone(preset: str, alone: Path, chosen: list[int]) -> dict[str, Result]:
    ctest("--preset", preset, "--output-junit", str(alone), "-j", "1", "-I", ",0,," + ",".join(map(str, chosen)))
    return read_results(alone)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--preset", required=True)
    parser.add_argument("--results", required=True, type=Path)
    parser.add_argument("--limit", type=float, default=LIMIT)
    parser.add_argument("--part", type=part_of, default=(1, 1),
                        help="the results are of part N of M, as in ctest -I N,,M")
    parser.add_argument("--slow-only-warns", action="store_true", help="a slow test warns and does not fail")
    options = parser.parse_args(argv)

    ran = {name: result for name, result in read_results(options.results).items() if result.status in RAN}
    if not ran:
        print(f"::error title=No test run::{options.results} holds no results of a ctest run")
        return 2
    exclude = quick_exclude(json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8")))
    listed, kept = (listed_names(path.read_text(encoding="utf-8")) for path in (LIST, KEPT))
    missing = [name for name in listed + kept if name not in ran]
    slow = slow_tests(ran, exclude, options.limit, kept)
    alone = options.results.resolve().with_suffix(".alone.xml")
    number = numbers(options.preset, alone) if slow or missing else {}
    missing = [name for name in missing if name not in number or in_part(number[name], options.part)]
    failed: set[str] = set()
    for _ in range(ALONE):
        if not slow:
            break
        again = run_alone(options.preset, alone, [number[name] for name in slow])
        passed = {name: result.seconds for name, result in again.items() if result.status == PASSED}
        failed |= slow.keys() - passed.keys()
        slow = {name: min(seconds, passed.get(name, seconds)) for name, seconds in slow.items()}
        slow = {name: seconds for name, seconds in slow.items() if seconds > options.limit}
    level = "warning" if options.slow_only_warns else "error"
    findings = report(slow, failed & slow.keys(), missing, options.limit, level)
    warnings = [finding for finding in findings if finding.level == "warning"]
    if warnings and os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as file:
            file.write(summary(warnings))
    lines = [line for f in findings for line in (f"::{f.level} title={f.title}::{f.text}", *f.rows)]
    quick = sum(1 for result in ran.values() if is_quick(result.labels, exclude))
    print("\n".join(lines or [f"{quick} quick tests, none over {options.limit} s; every listed test ran."]))
    return 1 if len(findings) > len(warnings) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
