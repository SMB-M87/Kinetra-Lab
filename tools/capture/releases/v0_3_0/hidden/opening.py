from __future__ import annotations

import random

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

from . import timeline
from .footage import open_picture, picture_of
from .paint import (BLACK_FACE, BOLD_FACE, INK, MIDDLE, RED, YELLOW, as_seen, blank, font, grade, rejected,
                    rejected_tile, shout, viewfinder, white_flash, write, zoom)
from .timeline import FALLS, HEIGHT, SHOTS, START, TILES, WIDTH, Shot

CUT = "CUT FROM THE FILM"
NEARER, NEARER_ROUND = 1.12, (0.45, 0.5)
FLASH = (0.22, 0.12, 0.05)
GRID_COLUMNS, GRID_ROWS, GRID_GAP = 7, 5, 5
TILE_BEGINS, TILE_REPEATS = 8, 46
NAME = 170
NAMED_AT = {"demo": (96, HEIGHT - 150, "lm"), "dotio": (900, HEIGHT - 120, "lm"), "i4sim": (96, HEIGHT - 345, "lm"),
            "reversi": (60, HEIGHT / 2, "lm"), "skatepark": (96, HEIGHT - 150, "lm"), "evo": (WIDTH - 96, 150, "rm")}
SMALLER = {"reversi": 140}
SIGNED = 26


def dive(shot: Shot, age: int) -> Image.Image:
    return as_seen(picture_of(shot, age))


def closer(shot: Shot, age: int) -> Image.Image:
    return zoom(picture_of(shot, age), NEARER + 0.05 * age / SHOTS["hero"].frames, NEARER_ROUND)


def hero(shot: Shot, age: int) -> Image.Image:
    return grade(closer(shot, age))


def freeze(shot: Shot, age: int) -> Image.Image:
    image = zoom(grade(picture_of(shot, age)), NEARER + 0.05 + 0.035 * min(1, age / 6) + 0.0004 * age, NEARER_ROUND)
    image = ImageEnhance.Brightness(ImageEnhance.Color(image).enhance(max(0.0, 1 - age / 5))).enhance(0.72)
    if age < len(FLASH):
        image = white_flash(image, FLASH[age])
    if age >= timeline.TAKE_FIVE_SHOWN:
        shout(image, "TAKE 5", age - timeline.TAKE_FIVE_SHOWN, (WIDTH / 2, HEIGHT - 190), 300, YELLOW)
    return image


def fourth_take(shot: Shot, age: int) -> Image.Image:
    fallen = age - shot.hit
    image = rejected(closer(shot, age))
    viewfinder(image, CUT, START[shot.name] + age)
    shout(image, "TAKE 4", age, (WIDTH - 130, 180), 140, anchor="rm")
    if fallen >= 2:
        shout(image, "FELL", fallen - 2, (WIDTH - 130, HEIGHT - 170), 170, RED, "rm")
    return image


def shuffled_tiles() -> list[str]:
    tiles = list(TILES)
    random.Random(11).shuffle(tiles)
    return tiles


def falls_shown(age: int) -> int:
    return min(len(FALLS), 1 + int(age * (len(FALLS) - 1) / timeline.GRID_FULL))


def count_of_falls(image: Image.Image, age: int, cell: tuple[float, float]) -> None:
    draw, half = ImageDraw.Draw(image), GRID_GAP / 2
    left, top = 5 * cell[0] + half, 4 * cell[1] + half
    middle = top + cell[1] / 2
    draw.rectangle((left, top, WIDTH - half, HEIGHT - half), fill=YELLOW)
    number = font(BLACK_FACE, 150)
    draw.text((left + 30, middle - 4), str(falls_shown(age)), font=number, fill=INK, anchor="lm")
    draw.text((left + 252, middle - 34), "HIDDEN FALLS", font=font(BLACK_FACE, 33), fill=INK, anchor="lm")
    draw.text((left + 252, middle + 10), "IN ONE MINUTE", font=font(BLACK_FACE, 33), fill=INK, anchor="lm")


def grid(_: Shot, age: int) -> Image.Image:
    image = blank(INK)
    cell = WIDTH / GRID_COLUMNS, HEIGHT / GRID_ROWS
    size = int(cell[0] - GRID_GAP), int(cell[1] - GRID_GAP)
    for place, name in enumerate(shuffled_tiles()[:falls_shown(age)]):
        shown_for = age - place * timeline.GRID_FULL / (len(FALLS) - 1)
        picture = int(TILE_BEGINS + max(0, shown_for)) % TILE_REPEATS
        tile = rejected_tile(open_picture(name, min(picture, timeline.TAKES[name].pictures - 1)), size)
        column, row = place % GRID_COLUMNS, place // GRID_COLUMNS
        image.paste(tile, (int(column * cell[0] + GRID_GAP / 2), int(row * cell[1] + GRID_GAP / 2)))
    count_of_falls(image, age, cell)
    return image


def one_world(shot: Shot, age: int) -> Image.Image:
    name = shot.name.removeprefix("world-")
    image = as_seen(picture_of(shot, age))
    x, y, anchor = NAMED_AT[name]
    shout(image, name.upper(), age, (x, y), SMALLER.get(name, NAME), anchor=anchor, pop=0.12)
    return image


def title_words(image: Image.Image, uncovered: float, bar_colour) -> None:
    face, (middle, centre) = font(BLACK_FACE, 236), MIDDLE
    draw, top = ImageDraw.Draw(image), centre - 128
    before, hidden = draw.textlength("WHAT I ", face), draw.textlength("HIDE", face)
    left = (WIDTH - before - hidden) / 2
    write(image, "WHAT I ", (left, top), face, anchor="lm")
    write(image, "FROM YOU", (middle, centre + 128), face)
    write(image, "HIDE", (left + before, top), face, YELLOW, "lm")
    if uncovered < 1:
        bar = left + before - 14 + (hidden + 28) * uncovered
        ImageDraw.Draw(image).rectangle((bar, top - 104, left + before + hidden + 14, top + 104), fill=bar_colour)


def title_ground(grown: float) -> Image.Image:
    soft = grade(open_picture("five", SHOTS["title"].begin)).filter(ImageFilter.GaussianBlur(16))
    return zoom(ImageEnhance.Brightness(ImageEnhance.Color(soft).enhance(0.5)).enhance(0.30), grown)


def signature(image: Image.Image, seen: float, words="KINETRA LAB") -> None:
    write(image, words, (WIDTH / 2, HEIGHT - 120), font(BOLD_FACE, 40), seen=min(1, seen), track=14)


def title(shot: Shot, age: int) -> Image.Image:
    image = title_ground(1.02 + 0.05 * age / shot.frames)
    since = age - timeline.TITLE_REVEALED
    title_words(image, 1 - (1 - max(0, min(1, since / 9))) ** 3, (238, 238, 240) if since < 0 else YELLOW)
    if age >= SIGNED:
        signature(image, (age - SIGNED) / 10)
    left = shot.frames - age
    return Image.blend(image, blank(), min(1, (19 - left) / 15)) if left <= 18 else image


DRAWN = {"dive": dive, "hero": hero, "freeze": freeze, "take-4": fourth_take, "grid": grid,
         **{f"world-{name}": one_world for name in timeline.WORLDS}, "title": title}
