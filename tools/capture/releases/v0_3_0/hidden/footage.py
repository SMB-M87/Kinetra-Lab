from __future__ import annotations

import os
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


def picture_of(shot: Shot, age: int, take: int = 0) -> Image.Image:
    return open_picture(shot.takes[take], min(shot.begin + age, shot.last_picture()))
