#!/usr/bin/env python3
from __future__ import annotations

import json
import os
import re
import sys
from pathlib import Path

FILE = re.compile(r"labs/[a-z0-9_]+/experiments/(tuning/)?[A-Za-z0-9_-]+\.json|tools/bench/tests/tune-smoke\.json")
VALUE = re.compile(r"[A-Za-z0-9_+][A-Za-z0-9_+.:-]*")
SEED = re.compile(r"[0-9]{1,10}")
LARGEST_SEED = 2**32 - 1
FILTERS = {"--variant": VALUE, "--scenario": VALUE, "--seed": SEED}
TRAILER = "bench:"


def trailers(message: str) -> list[str]:
    found: list[str] = []
    inside = False
    for line in message.splitlines():
        if line.strip().lower().startswith(TRAILER):
            found.append(line.strip()[len(TRAILER) :])
            inside = True
        elif inside and line.strip() and (line[0].isspace() or line.startswith("--")):
            found[-1] += f" {line}"
        else:
            inside = False
    return found


def requests(text: str, message: str) -> list[str]:
    if text.strip():
        parts = text.split(";")
    else:
        parts = trailers(message)
    return [" ".join(part.split()) for part in parts if part.strip()]


def command_for(file: str, content: object) -> str:
    if isinstance(content, dict) and "lab" in content:
        return "run"
    if isinstance(content, dict) and "experiment" in content and "parameters" in content:
        return "tune"
    raise ValueError(
        f"{file}: names no lab, so it is no experiment for kinetra_bench run, "
        "and not both an experiment and parameters, so it is no tuning for kinetra_bench tune"
    )


def job(request: str, number: int, root: Path) -> dict[str, str]:
    file, *filters = request.split()
    if not FILE.fullmatch(file):
        raise ValueError(f"{file}: not an experiment file, labs/<lab>/experiments/<name>.json, nor a tuning file, labs/<lab>/experiments/tuning/<name>.json")
    if not (root / file).is_file():
        raise ValueError(f"{file}: no such file in this commit")
    try:
        content = json.loads((root / file).read_text(encoding="utf-8"))
    except ValueError:
        raise ValueError(f"{file}: not valid JSON") from None
    command = command_for(file, content)
    if command == "tune" and filters:
        raise ValueError(f"{request}: a tuning takes no filters; its file names the scenarios and seeds")
    if len(filters) % 2:
        raise ValueError(f"{request}: every filter needs a value")
    for option, value in zip(filters[::2], filters[1::2]):
        if option not in FILTERS:
            raise ValueError(f"{option}: unknown filter; use {', '.join(FILTERS)}")
        if not FILTERS[option].fullmatch(value) or (option == "--seed" and int(value) > LARGEST_SEED):
            raise ValueError(f"{option} {value}: not a valid value")
    path = Path(file)
    return {
        "name": f"{number}-{path.parts[1]}-{path.stem}",
        "command": command,
        "file": file,
        "filters": " ".join(filters),
    }


def plan(text: str, message: str, root: Path) -> list[dict[str, str]]:
    asked = requests(text, message)
    if not asked:
        raise ValueError(f"no experiment named: add a line 'Bench: <file> [filters]' to the commit message")
    return [job(request, number, root) for number, request in enumerate(asked, 1)]


def main() -> int:
    try:
        jobs = plan(os.environ.get("INPUT", ""), os.environ.get("MESSAGE", ""), Path.cwd())
    except ValueError as error:
        print(f"::error title=Bench::{error}", file=sys.stderr)
        return 1
    print(f"jobs={json.dumps(jobs)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
