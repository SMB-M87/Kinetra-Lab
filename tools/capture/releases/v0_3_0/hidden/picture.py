from __future__ import annotations

import sys
from multiprocessing import Pool

from . import opening, wall, worlds
from .footage import WORK, filmed
from .timeline import FIRST_CUT, FRAMES, SHOTS, TAKES, on_screen

DRAWN = opening.DRAWN | worlds.DRAWN | wall.DRAWN
PICTURES = WORK / "pictures"


def draw(frame: int) -> None:
    shot, age = on_screen(frame)
    DRAWN[shot.name](shot, age).save(PICTURES / f"{frame:05d}.jpg", quality=95, subsampling=0)


def main(wanted: list[str]) -> None:
    if missing := set(SHOTS) ^ set(DRAWN):
        raise SystemExit(f"hidden: shots without a drawing, or the other way round: {sorted(missing)}")
    for take in set(TAKES) - {FIRST_CUT}:
        filmed(take)
    PICTURES.mkdir(parents=True, exist_ok=True)
    frames = [frame for frame in range(FRAMES) if not wanted or on_screen(frame)[0].name in wanted]
    with Pool(4) as pool:
        for _ in pool.imap(draw, frames, 8):
            pass


if __name__ == "__main__":
    main(sys.argv[1:])
