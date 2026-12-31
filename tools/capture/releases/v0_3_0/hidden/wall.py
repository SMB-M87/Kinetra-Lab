from __future__ import annotations

from functools import lru_cache

from PIL import Image, ImageDraw, ImageEnhance

from . import timeline
from .footage import WORK
from .motion import eased
from .paint import BLACK_FACE, INK, SIZE, YELLOW, cover, font, write
from .timeline import HEIGHT, WALL, WIDTH, Shot

SIDE = 21
SMALL, LARGE = (320, 180), (640, 360)
CLOSE_LEFT, CLOSE_TOP, CLOSE_SIDE = 7, 7, 7
FIRST_VIEW, LAST_CLOSE_VIEW = 4.2, 4.6
FIRST_MIDDLE, LAST_CLOSE_MIDDLE = (10.0, 9.9), (11.0, 10.9)
COUNT_BOX = (1220, 850, WIDTH, HEIGHT)

Slot = tuple[int, int]
View = tuple[float, tuple[float, float]]


def is_close(slot: Slot) -> bool:
    return 0 <= slot[0] - CLOSE_LEFT < CLOSE_SIDE and 0 <= slot[1] - CLOSE_TOP < CLOSE_SIDE


def slots() -> list[Slot]:
    in_order = [(column, row) for row in range(SIDE) for column in range(SIDE)][:len(WALL)]
    return sorted(in_order, key=lambda slot: not is_close(slot))


def tile(blob: str, size: tuple[int, int]) -> Image.Image:
    gap = size[0] // 53
    picture = Image.open(WORK / "wall" / f"{blob}.png").convert("RGB")
    small = cover(picture, (size[0] - gap, size[1] - gap))
    return ImageEnhance.Color(ImageEnhance.Brightness(small).enhance(1.7)).enhance(1.15)


def tiled(size: tuple[int, int], left: int, top: int, side: int) -> Image.Image:
    wall = Image.new("RGB", (side * size[0], side * size[1]), INK)
    for (column, row), (_, blob) in zip(slots(), WALL, strict=True):
        if 0 <= column - left < side and 0 <= row - top < side:
            wall.paste(tile(blob, size), ((column - left) * size[0], (row - top) * size[1]))
    return wall


@lru_cache(None)
def whole_wall() -> Image.Image:
    return tiled(SMALL, 0, 0, SIDE)


@lru_cache(None)
def close_wall() -> Image.Image:
    return tiled(LARGE, CLOSE_LEFT, CLOSE_TOP, CLOSE_SIDE)


def seen(view: View) -> Image.Image:
    side, (column, row) = view
    corners = column - side / 2, row - side / 2, column + side / 2, row + side / 2
    near = min(corners[0] - CLOSE_LEFT, corners[1] - CLOSE_TOP) >= 0 and max(
        corners[2] - CLOSE_LEFT, corners[3] - CLOSE_TOP) <= CLOSE_SIDE
    wall, size, first = (close_wall(), LARGE, (CLOSE_LEFT, CLOSE_TOP)) if near else (whole_wall(), SMALL, (0, 0))
    box = tuple((corner - start) * length for corner, start, length in zip(corners, first * 2, size * 2, strict=True))
    return wall.resize(SIZE, Image.LANCZOS, box=box)


def mixed_view(first: View, last: View, share: float) -> View:
    side = first[0] * (last[0] / first[0]) ** share
    moved = (side - first[0]) / (last[0] - first[0])
    return side, tuple(a + (b - a) * moved for a, b in zip(first[1], last[1], strict=True))


def close(shot: Shot, age: int) -> Image.Image:
    return seen(mixed_view((FIRST_VIEW, FIRST_MIDDLE), (LAST_CLOSE_VIEW, LAST_CLOSE_MIDDLE), age / shot.frames))


def count(image: Image.Image, share: float) -> None:
    draw, (left, top, _, bottom) = ImageDraw.Draw(image), COUNT_BOX
    middle, shown = (top + bottom) / 2, round(len(WALL) * share)
    draw.rectangle(COUNT_BOX, fill=YELLOW)
    draw.text((left + 330, middle - 2), str(shown), font=font(BLACK_FACE, 150), fill=INK, anchor="rm")
    for words, above in (("PICTURES", 25), ("THROWN AWAY", -25)):
        draw.text((left + 356, middle - above), words, font=font(BLACK_FACE, 40), fill=INK, anchor="lm")


def wall(_: Shot, age: int) -> Image.Image:
    back = eased(age / timeline.WALL_ALL_SEEN)
    image = seen(mixed_view((LAST_CLOSE_VIEW, LAST_CLOSE_MIDDLE), (SIDE, (SIDE / 2, SIDE / 2)), back))
    signed = min(1, max(0, (age - timeline.WALL_DIMS) / 8))
    if not signed:
        count(image, back)
        return image
    image = ImageEnhance.Brightness(image).enhance(1 - 0.8 * signed)
    corner = (WIDTH - 90, HEIGHT - 80)
    write(image, "Made by Kinetra and a Karen", corner, font(BLACK_FACE, 44), anchor="rm", seen=signed)
    return image


DRAWN = {"wall-close": close, "wall": wall}
