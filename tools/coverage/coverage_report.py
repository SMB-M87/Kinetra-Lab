#!/usr/bin/env python3
"""Writes the coverage report of Lab's logic from a build of the `coverage` preset.

After the preset's tests ran, gcovr reads the counters in the build directory and writes,
into the output directory, `index.html` with every file's lines and branches, and
`summary.json`; this script adds `summary.md`, a table of line, function and branch
coverage per module (Demo, Dotio, i4sim, Reversi, labs/shared and the bench), which CI
appends to the run's summary. See https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-coverage.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import subprocess
import sys
from collections.abc import Iterable, Mapping, Sequence

MODULES = (
    ("Demo", "labs/demo/"),
    ("Dotio", "labs/dotio/"),
    ("i4sim", "labs/i4sim/"),
    ("Reversi", "labs/reversi/"),
    ("Skatepark", "labs/skatepark/"),
    ("Shared (labs/shared)", "labs/shared/"),
    ("Bench (tools/bench)", "tools/bench/"),
)
METRICS = ("line", "function", "branch")
SUSPICIOUS_HITS = 2**40
TITLE = "Kinetra-Lab logic coverage"


def module_of(filename: str) -> str | None:
    if "/tests/" in filename:
        return None
    for name, prefix in MODULES:
        if filename.startswith(prefix):
            return name
    return None


def totals(files: Iterable[Mapping]) -> dict[str, dict[str, int]]:
    result = {name: {f"{m}_{k}": 0 for m in METRICS for k in ("covered", "total")} for name, _ in MODULES}
    result["Total"] = dict(result[MODULES[0][0]])
    for entry in files:
        name = module_of(entry["filename"])
        if name is None:
            continue
        for metric in METRICS:
            for kind in ("covered", "total"):
                key = f"{metric}_{kind}"
                result[name][key] += int(entry.get(key, 0))
                result["Total"][key] += int(entry.get(key, 0))
    return result


def percent(covered: int, total: int) -> str:
    return f"{100 * covered / total:.1f} %"


def markdown(counts: Mapping[str, Mapping[str, int]], title: str) -> str:
    lines = [f"### {title}", "", "| Module | Lines | Functions | Branches |", "| --- | --- | --- | --- |"]
    for name in [n for n, _ in MODULES] + ["Total"]:
        row = counts[name]
        if row["line_total"] == 0 and name != "Total":
            continue
        cells = [
            f"{percent(row[f'{m}_covered'], row[f'{m}_total'])} ({row[f'{m}_covered']}/{row[f'{m}_total']})"
            if row[f"{m}_total"]
            else "–"
            for m in METRICS
        ]
        label = f"**{name}**" if name == "Total" else name
        lines.append(f"| {label} | " + " | ".join(cells) + " |")
    lines += [
        "",
        "The logic suites of the `coverage` preset, without the soak runs, the gates (label `gate`) "
        "and the suites named `kinetra_evo*`, whose sources the report does not include; tests and their "
        "helpers are not counted. Every file's lines and branches are in the `coverage-report` artifact.",
        "",
    ]
    return "\n".join(lines)


def gcovr_command(gcovr: str, root: pathlib.Path, build: pathlib.Path, output: pathlib.Path,
                  title: str = TITLE) -> list[str]:
    filters = []
    for _, prefix in MODULES:
        filters += ["--filter", str(root / prefix)]
    return [
        gcovr,
        "--root", str(root),
        "--object-directory", str(build),
        *filters,
        "--exclude", r".*/tests/.*",
        "--exclude-directories", re.escape(str(build / "CMakeFiles")) + r"/[0-9][^/]*",
        "--gcov-ignore-parse-errors", "negative_hits.warn_once_per_file",
        "--gcov-suspicious-hits-threshold", str(SUSPICIOUS_HITS),
        "--exclude-unreachable-branches",
        "--exclude-throw-branches",
        "--json-summary-pretty", "--json-summary", str(output / "summary.json"),
        "--html-details", str(output / "index.html"),
        "--html-title", title,
        "--txt-summary",
        str(build),
    ]


def run_gcovr(gcovr: str, root: pathlib.Path, build: pathlib.Path, output: pathlib.Path,
              title: str = TITLE) -> None:
    subprocess.run(gcovr_command(gcovr, root, build, output, title), check=True)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--gcovr", default="gcovr", help="the gcovr program (8.9 in CI)")
    parser.add_argument("--build", default="build-coverage", help="the coverage preset's build directory")
    parser.add_argument("--output", default="coverage-report", help="the directory to write into")
    parser.add_argument("--summary-only", metavar="JSON",
                        help="only turn an existing gcovr JSON summary into summary.md")
    parser.add_argument("--root", default=None, help="the Lab checkout (default: this script's)")
    parser.add_argument("--title", default=TITLE,
                        help="the HTML report's title (CI names the branch and commit)")
    args = parser.parse_args(argv)

    root = pathlib.Path(args.root or pathlib.Path(__file__).resolve().parents[2])
    output = pathlib.Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    summary = pathlib.Path(args.summary_only) if args.summary_only else output / "summary.json"
    if not args.summary_only:
        build = (root / args.build).resolve()
        if not build.is_dir():
            print(f"coverage_report: no build directory {build}; run `cmake --workflow --preset coverage`",
                  file=sys.stderr)
            return 2
        try:
            run_gcovr(args.gcovr, root, build, output, args.title)
        except (OSError, subprocess.CalledProcessError) as error:
            print(f"coverage_report: gcovr failed: {error}", file=sys.stderr)
            return 2
    files = json.loads(summary.read_text())["files"]
    (output / "summary.md").write_text(markdown(totals(files), "Coverage of Lab's logic"))
    print((output / "summary.md").read_text())
    return 0


if __name__ == "__main__":
    sys.exit(main())
