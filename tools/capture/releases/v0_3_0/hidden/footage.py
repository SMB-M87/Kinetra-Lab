from __future__ import annotations

import os
from functools import lru_cache
from pathlib import Path

from PIL import Image

from .timeline import TAKES, Shot

WORK = Path(os.environ["HIDDEN_WORK"])


def folder(take: str) -> Path:
    return WORK / "takes" / take


def filmed(take: str) -> list[Path]:
    pictures = sorted(folder(take).glob("*.png"))
    if len(pictures) != TAKES[take].pictures:
        raise SystemExit(f"hidden: take {take} has {len(pictures)} pictures, the timeline asks {TAKES[take].pictures}")
    return pictures


def open_picture(take: str, picture: int) -> Image.Image:
    return Image.open(folder(take) / f"frame-{picture + 1:04d}.png").convert("RGB")


@lru_cache(None)
def places(take: str, file: str = "places.txt") -> tuple[tuple[int, int], ...]:
    lines = (folder(take) / file).read_text(encoding="utf-8").splitlines()
    return tuple((int(x), int(y)) for x, y in (line.split() for line in lines))


def picture_of(shot: Shot, age: int, take: int = 0) -> Image.Image:
    return open_picture(shot.takes[take], min(shot.begin + age, shot.last_picture()))
