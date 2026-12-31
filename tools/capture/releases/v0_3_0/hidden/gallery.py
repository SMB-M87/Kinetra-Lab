from __future__ import annotations

import subprocess
import sys
from io import BytesIO

from PIL import Image

from .footage import WORK
from .timeline import WALL

HISTORY = WORK / "history.git"
STILLS = WORK / "wall"


def git(*arguments: str, given: bytes | None = None) -> bytes:
    return subprocess.run(["git", "-C", str(HISTORY), *arguments], input=given, check=True, capture_output=True).stdout


def fetch(source: str, blobs: list[str]) -> None:
    if not HISTORY.exists():
        subprocess.run(["git", "init", "--quiet", "--bare", str(HISTORY)], check=True)
    git("-c", "fetch.negotiationAlgorithm=noop", "fetch", "--quiet", "--no-tags", "--no-write-fetch-head", "--depth=1",
        "--stdin", source, given="\n".join(blobs).encode())


def save_middle_picture(blob: str) -> None:
    picture = Image.open(BytesIO(git("cat-file", "blob", blob)))
    picture.seek(getattr(picture, "n_frames", 1) // 2)
    half_done = STILLS / f"{blob}.part"
    picture.convert("RGB").save(half_done, "PNG")
    half_done.rename(STILLS / f"{blob}.png")


def main(source: str) -> None:
    STILLS.mkdir(parents=True, exist_ok=True)
    missing = [blob for _, blob in WALL if not (STILLS / f"{blob}.png").exists()]
    if missing:
        fetch(source, missing)
    for blob in missing:
        save_middle_picture(blob)


if __name__ == "__main__":
    main(*sys.argv[1:])
