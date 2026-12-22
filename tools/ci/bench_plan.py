#!/usr/bin/env python3
from __future__ import annotations

import json
import os
import re
import sys
from pathlib import Path

FILE = re.compile(r"labs/[a-z0-9_]+/experiments/[A-Za-z0-9_-]+\.json")
VALUE = re.compile(r"[A-Za-z0-9_+][A-Za-z0-9_+.:-]*")
SEED = re.compile(r"[0-9]{1,10}")
LARGEST_SEED = 2**32 - 1
FILTERS = {"--variant": VALUE, "--scenario": VALUE, "--seed": SEED}
TRAILER = "Bench:"


def requests(text: str, message: str) -> list[str]:
    if text.strip():
        parts = text.split(";")
    else:
        lines = (line.strip() for line in message.splitlines())
        parts = [line[len(TRAILER) :] for line in lines if line.startswith(TRAILER)]
    return [" ".join(part.split()) for part in parts if part.strip()]


def job(request: str, number: int, root: Path) -> dict[str, str]:
    file, *filters = request.split()
    if not FILE.fullmatch(file):
        raise ValueError(f"{file}: not an experiment file, labs/<lab>/experiments/<name>.json")
    if not (root / file).is_file():
        raise ValueError(f"{file}: no such file in this commit")
    if len(filters) % 2:
        raise ValueError(f"{request}: every filter needs a value")
    for option, value in zip(filters[::2], filters[1::2]):
        if option not in FILTERS:
            raise ValueError(f"{option}: unknown filter; use {', '.join(FILTERS)}")
        if not FILTERS[option].fullmatch(value) or (option == "--seed" and int(value) > LARGEST_SEED):
            raise ValueError(f"{option} {value}: not a valid value")
    path = Path(file)
    return {"name": f"{number}-{path.parts[1]}-{path.stem}", "file": file, "filters": " ".join(filters)}


def plan(text: str, message: str, root: Path) -> list[dict[str, str]]:
    asked = requests(text, message)
    if not asked:
        raise ValueError(f"no experiment named: add a line '{TRAILER} <file> [filters]' to the commit message")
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
