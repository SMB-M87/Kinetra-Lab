from __future__ import annotations

import random

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

from . import timeline
from .footage import open_picture, picture_of
from .paint import (BLACK_FACE, BOLD_FACE, INK, MIDDLE, RED, WHITE, YELLOW, blank, font, grade, rejected,
                    rejected_tile, shaken, shout, torn, viewfinder, white_flash, write, zoom)
from .timeline import FALLS, HEIGHT, SHOTS, START, TILES, WIDTH, Shot

CUT = "CUT FROM THE FILM"
GRID_COLUMNS, GRID_ROWS, GRID_GAP = 7, 5, 5
TILE_BEGINS, TILE_REPEATS = 8, 46
WORLDS = {"world-1": ("DOTIO", 1.15, (0.55, 0.45)), "world-2": ("I4SIM", 1.3, (0.6, 0.35)),
          "world-3": ("REVERSI", 1.0, (0.5, 0.5))}
SIGNED = 36


def hero(shot: Shot, age: int) -> Image.Image:
    return zoom(grade(picture_of(shot, age)), 1.0 + 0.05 * age / shot.frames)


def freeze(shot: Shot, age: int) -> Image.Image:
    image = zoom(grade(picture_of(shot, age)), 1.05 + 0.035 * min(1, age / 6) + 0.0004 * age)
    image = ImageEnhance.Brightness(ImageEnhance.Color(image).enhance(max(0.0, 1 - age / 5))).enhance(0.72)
    if age == 0:
        image = white_flash(image, 0.7)
    if age >= timeline.TAKE_FIVE_SHOWN:
        shout(image, "TAKE 5", age - timeline.TAKE_FIVE_SHOWN, (WIDTH / 2, HEIGHT - 190), 300, YELLOW)
    return image


def rewind(shot: Shot, age: int) -> Image.Image:
    image = torn(rejected(picture_of(shot, age)), START[shot.name] + age, bands=7, reach=90, colours=8)
    draw, (x, y) = ImageDraw.Draw(image), MIDDLE
    for point in (x - 110, x + 10):
        draw.polygon([(point, y), (point + 110, y - 75), (point + 110, y + 75)], fill=WHITE)
    return image


def one_fall(shot: Shot, age: int) -> Image.Image:
    fallen = age - shot.hit
    image = zoom(rejected(picture_of(shot, age)), 1.06 + 0.05 * min(1, max(0, fallen) / 4),
                 moved=shaken(fallen, 26, age))
    if age < 2:
        image = white_flash(image, 0.55)
    viewfinder(image, CUT, START[shot.name] + age)
    shout(image, f"TAKE {shot.name[-1]}", age, (WIDTH - 130, 180), 140, anchor="rm")
    if fallen >= 2:
        shout(image, "FELL", fallen - 2, (WIDTH - 130, HEIGHT - 170), 170, RED, "rm")
    return image


def side_by_side(shot: Shot, age: int) -> Image.Image:
    image, fallen, half = blank(WHITE), age - shot.hit, WIDTH // 2
    to_come = (1 - min(1, (age + 1) / 5)) ** 3
    for side in (0, 1):
        ride = zoom(rejected(picture_of(shot, age, side)), 1.10, (0.42, 0.6), shaken(fallen, 22, age))
        place = 0 if side == 0 else int(half + 5 + to_come * half)
        image.paste(ride.crop((330, 0, 330 + half - 5, HEIGHT)), (place, 0))
    for side in (0, 1):
        middle = half * (side + 0.5)
        if age >= timeline.BOTH_TAKES_NAMED:
            shout(image, f"TAKE {side + 1}", age - timeline.BOTH_TAKES_NAMED, (middle, 150), 130, pop=0.15)
        if fallen >= 2:
            shout(image, "FELL", fallen - 2, (middle, HEIGHT - 130), 150, RED)
    return image


def short_fall(shot: Shot, age: int) -> Image.Image:
    fallen = age - shot.hit
    image = zoom(rejected(picture_of(shot, age)), 1.06 + 0.09 * min(1, max(0, fallen + 1) / 3),
                 moved=shaken(fallen, 34, age))
    if age == 0:
        image = white_flash(image, 0.45)
    viewfinder(image, CUT, START[shot.name] + age)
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
    late = age - timeline.GRID_FULL
    size = int(150 * (1 + 0.25 * max(0, 1 - late / 5))) if late >= 0 else 150
    draw.rectangle((left, top, WIDTH - half, HEIGHT - half), fill=YELLOW)
    number = font(BLACK_FACE, min(size, 185))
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
        if shown_for < 2:
            tile = white_flash(tile, 0.7)
        column, row = place % GRID_COLUMNS, place // GRID_COLUMNS
        image.paste(tile, (int(column * cell[0] + GRID_GAP / 2), int(row * cell[1] + GRID_GAP / 2)))
    count_of_falls(image, age, cell)
    return image


def six_at_once(shot: Shot, age: int) -> Image.Image:
    image = zoom(rejected(picture_of(shot, age)), 1.04 + 0.10 * age / shot.frames, (0.45, 0.6),
                 shaken(age - shot.hit, 30, age))
    viewfinder(image, "SAME SKATER, SIX TRIES AT ONCE", START[shot.name] + age)
    if age >= timeline.NONE_SHOWN:
        shout(image, "0", age - timeline.NONE_SHOWN, (WIDTH - 96, HEIGHT - 235), 250, YELLOW, "rm")
        write(image, "SHOWN IN THE GAME", (WIDTH - 100, HEIGHT - 82), font(BOLD_FACE, 36), anchor="rm", track=3)
    return image


def one_world(shot: Shot, age: int) -> Image.Image:
    name, by, centre = WORLDS[shot.name]
    image = grade(zoom(picture_of(shot, age), by + 0.05 * age / shot.frames, centre), 1.15, 1.05, (1, 1, 1))
    shout(image, name, age, (96, HEIGHT - 150), 170, anchor="lm")
    return white_flash(image, 0.35) if age == 0 else image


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


DRAWN = {"hero": hero, "freeze": freeze, "rewind": rewind, "take-1": one_fall, "take-2": side_by_side,
         "take-3": one_fall, "take-4": one_fall, "fall-1": short_fall, "fall-2": short_fall, "fall-3": short_fall,
         "fall-4": short_fall, "grid": grid, "six": six_at_once, "world-1": one_world, "world-2": one_world,
         "world-3": one_world, "title": title}
