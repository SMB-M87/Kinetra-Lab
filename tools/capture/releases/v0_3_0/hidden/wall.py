from __future__ import annotations

from functools import lru_cache

from PIL import Image, ImageDraw, ImageEnhance

from . import timeline
from .footage import WORK
from .motion import eased
from .paint import BLACK_FACE, BOLD_FACE, INK, SIZE, YELLOW, cover, font, write
from .timeline import HEIGHT, WALL, Shot

SIDE = 22
TILE = (320, 180)
GAP = 6
COUNT_AT = (12, 17)
CLOSE_LEFT, CLOSE_TOP, CLOSE_SIDE = 9, 7, 7
FIRST_VIEW, FIRST_MIDDLE = 6.4, (12.5, 10.5)

Slot = tuple[int, int]


def free_slots() -> list[Slot]:
    return [(column, row) for row in range(SIDE) for column in range(SIDE)
            if column < COUNT_AT[0] or row < COUNT_AT[1]]


def is_close(slot: Slot) -> bool:
    return 0 <= slot[0] - CLOSE_LEFT < CLOSE_SIDE and 0 <= slot[1] - CLOSE_TOP < CLOSE_SIDE


def slots() -> list[Slot]:
    return sorted(free_slots(), key=lambda slot: not is_close(slot))


def tile(name: str, blob: str) -> Image.Image:
    picture = Image.open(WORK / "wall" / f"{blob}.png").convert("RGB")
    small = cover(picture, (TILE[0] - GAP, TILE[1] - GAP))
    return ImageEnhance.Color(ImageEnhance.Brightness(small).enhance(1.7)).enhance(1.15)


def count_card() -> Image.Image:
    width, height = (SIDE - COUNT_AT[0]) * TILE[0] - GAP, (SIDE - COUNT_AT[1]) * TILE[1] - GAP
    card = Image.new("RGB", (width, height), YELLOW)
    draw, middle = ImageDraw.Draw(card), height / 2
    number, left = font(BLACK_FACE, 700), 110
    draw.text((left, middle), str(len(WALL)), font=number, fill=INK, anchor="lm")
    left += draw.textlength(str(len(WALL)), font=number) + 90
    for words, above in (("PICTURES", 105), ("THROWN AWAY", -105)):
        draw.text((left, middle - above), words, font=font(BLACK_FACE, 180), fill=INK, anchor="lm")
    return card


@lru_cache(None)
def whole_wall() -> Image.Image:
    wall = Image.new("RGB", (SIDE * TILE[0], SIDE * TILE[1]), INK)
    for (column, row), (name, blob) in zip(slots(), WALL, strict=True):
        wall.paste(tile(name, blob), (column * TILE[0] + GAP // 2, row * TILE[1] + GAP // 2))
    wall.paste(count_card(), (COUNT_AT[0] * TILE[0] + GAP // 2, COUNT_AT[1] * TILE[1] + GAP // 2))
    return wall


def view(age: int) -> tuple[float, float, float, float]:
    drawn_back = eased((age - timeline.WALL_BEGINS_TO_MOVE) / (timeline.WALL_ALL_SEEN - timeline.WALL_BEGINS_TO_MOVE))
    side = FIRST_VIEW * (SIDE / FIRST_VIEW) ** drawn_back
    share = (side - FIRST_VIEW) / (SIDE - FIRST_VIEW)
    column, row = (first + (SIDE / 2 - first) * share for first in FIRST_MIDDLE)
    corners = column - side / 2, row - side / 2, column + side / 2, row + side / 2
    return tuple(corner * size for corner, size in zip(corners, TILE * 2, strict=True))


def signed(image: Image.Image, seen: float) -> Image.Image:
    image = ImageEnhance.Brightness(image).enhance(1 - 0.78 * seen)
    write(image, "Made by Kinetra and a Karen", (60, HEIGHT - 56), font(BOLD_FACE, 44), anchor="ls", seen=seen)
    return image


def wall(_: Shot, age: int) -> Image.Image:
    image = whole_wall().resize(SIZE, Image.LANCZOS, box=view(age))
    dimmed = min(1, max(0, (age - timeline.WALL_DIMS) / 14))
    return signed(image, dimmed) if dimmed else image


DRAWN = {"wall": wall}
