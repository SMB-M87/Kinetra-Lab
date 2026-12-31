from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

from .footage import WORK, folder
from .timeline import TAKES

RAW = WORK / "raw"


def run(command: list[str | Path], log: Path, **variables: str) -> None:
    with log.open("w", encoding="utf-8") as out:
        done = subprocess.run(command, stdout=out, stderr=subprocess.STDOUT, env=os.environ | variables)
    if done.returncode:
        raise SystemExit(f"hidden: {Path(command[0]).name} stopped, see {log}")


def count_pictures(take: str, pictures: int, wanted: int) -> None:
    if pictures != wanted:
        raise SystemExit(f"hidden: take {take} has {pictures} pictures and needs {wanted}")


def keep(take: str) -> None:
    filmed = RAW / TAKES[take].scene
    count_pictures(take, len(list(filmed.glob("*.png"))), TAKES[take].pictures)
    filmed.rename(folder(take))


def film(capture: Path, takes: list[str]) -> None:
    scenes = [TAKES[take].scene for take in takes]
    for scene in scenes:
        shutil.rmtree(RAW / scene, ignore_errors=True)
    run([capture, RAW, *scenes], RAW / "capture.log")
    for take in takes:
        keep(take)


def main(capture: str) -> None:
    RAW.mkdir(parents=True, exist_ok=True)
    (WORK / "takes").mkdir(exist_ok=True)
    missing = [take for take in TAKES if not folder(take).exists()]
    if missing:
        film(Path(capture), missing)


if __name__ == "__main__":
    main(*sys.argv[1:])
