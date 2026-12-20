#!/usr/bin/env python3
"""Reports how much of its time limit CI's coverage step used, and warns when the margin runs thin.

The step `Logic suites with coverage counters` configures, builds and runs the `coverage`
test preset under `timeout-minutes`; when the suites creep up to that limit, the job is cut
off on `main` without a failing test (SMB-M87/Kinetra-Lab#1132). This script reads the
step's elapsed seconds and ctest's output, writes one line of Markdown with the margin and
the slowest tests, and prints a GitHub `::warning::` once the step used more than its
budget, a share of the limit. See https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-coverage.
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys
from collections.abc import Sequence

BUDGET_SHARE = 0.75
SLOWEST = 5
PASSED = re.compile(r"Test +#\d+: (.+?) \.*\s*(?:Passed|\*\*\*\S+(?: [A-Za-z]+)*) +([0-9.]+) sec")


def slowest_tests(ctest_output: str, count: int = SLOWEST) -> list[tuple[str, float]]:
    times = [(name, float(seconds)) for name, seconds in PASSED.findall(ctest_output)]
    return sorted(times, key=lambda item: item[1], reverse=True)[:count]


def minutes(seconds: float) -> str:
    whole = int(round(seconds))
    return f"{whole // 60}m {whole % 60:02d}s"


def report(elapsed: float, limit_minutes: float, ctest_output: str, share: float = BUDGET_SHARE) -> tuple[str, bool]:
    limit = limit_minutes * 60
    over = elapsed > share * limit
    slow = ", ".join(f"`{name}` {seconds:.0f} s" for name, seconds in slowest_tests(ctest_output))
    line = (
        f"Coverage step: {minutes(elapsed)} of {minutes(limit)}, margin {minutes(limit - elapsed)}; "
        f"budget {share:.0%} of the limit{' exceeded' if over else ''}."
    )
    if slow:
        line += f" Slowest tests: {slow}."
    return line, over


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--elapsed", type=float, required=True, help="seconds the step has run")
    parser.add_argument("--limit-minutes", type=float, required=True, help="the step's timeout-minutes")
    parser.add_argument("--ctest-log", type=pathlib.Path, help="ctest's output, for the slowest tests")
    parser.add_argument("--share", type=float, default=BUDGET_SHARE, help="the budget as a share of the limit")
    parser.add_argument("--summary", type=pathlib.Path, help="a Markdown file to append the line to")
    args = parser.parse_args(argv)
    output = args.ctest_log.read_text(errors="replace") if args.ctest_log and args.ctest_log.exists() else ""
    line, over = report(args.elapsed, args.limit_minutes, output, args.share)
    print(line)
    if args.summary:
        with args.summary.open("a") as summary:
            summary.write(line + "\n\n")
    if over:
        print(
            f"::warning title=Coverage step near its limit::{line} Move a suite that adds no coverage "
            "out of the coverage preset (label `gate`) before raising the limit."
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
