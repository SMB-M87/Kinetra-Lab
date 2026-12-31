from __future__ import annotations

from PIL import Image, ImageDraw, ImageEnhance

from . import timeline
from .footage import picture_of
from .opening import signature, title_ground, title_words
from .paint import (BLACK_FACE, INK, RED, YELLOW, blank, cover, font, grade, rejected, shout, torn, viewfinder,
                    white_flash, write, zoom)
from .timeline import HEIGHT, LINES, RATE, SHOTS, START, WIDTH, Shot

NEUTRAL = (1, 1, 1)
LIST_LEFT, LIST_RIGHT, LIST_TOP = 1548, 1888, 96
NUMBER_PLACE = (70, HEIGHT - 60)
SPOKEN_AT = {line.key: round(line.after * RATE) for line in LINES}
BOARD_VIEWS = {"your-turn": (1.0, (0.5, 0.5)), "first-guess": (1.3, (0.58, 0.385)),
               "second-guess": (1.5, (0.607, 0.333)), "wrong-guess": (1.0, (0.5, 0.5))}


def as_seen(image: Image.Image) -> Image.Image:
    return grade(image, 1.12, 1.05, NEUTRAL)


def since(shot: Shot, age: int, picture: int) -> int:
    return shot.begin + age - picture


def list_entry(image: Image.Image, words: str, age: int, top: int, colour) -> None:
    shout(image, words, age, ((LIST_LEFT + LIST_RIGHT) / 2, top), 150, colour)


def list_of_moves(image: Image.Image, picture: int) -> None:
    middle = (LIST_LEFT + LIST_RIGHT) / 2
    ImageDraw.Draw(image).rounded_rectangle((LIST_LEFT, LIST_TOP, LIST_RIGHT, HEIGHT - LIST_TOP), 18, fill=INK)
    write(image, "YOUR", (middle, 160), font(BLACK_FACE, 44), anchor="mm")
    write(image, "NEXT MOVES", (middle, 212), font(BLACK_FACE, 44), anchor="mm")
    if picture >= timeline.FIRST_GUESS_SHOWN:
        list_entry(image, "E2", picture - timeline.FIRST_GUESS_SHOWN, 350, YELLOW)
    if picture >= timeline.SECOND_GUESS_SHOWN:
        list_entry(image, "E1", picture - timeline.SECOND_GUESS_SHOWN, 510, YELLOW)
    if picture >= timeline.PLAYER_DISC_LANDS:
        write(image, "YOU PLAYED", (middle, 700), font(BLACK_FACE, 44))
        list_entry(image, "F3", picture - timeline.PLAYER_DISC_LANDS, 820, RED)


def board(shot: Shot, age: int) -> Image.Image:
    by, centre = BOARD_VIEWS[shot.name]
    image = zoom(as_seen(picture_of(shot, age)), by + 0.02 * age / shot.frames, centre)
    if shot.name != "your-turn":
        list_of_moves(image, shot.begin + age)
    return image


def chase(shot: Shot, age: int) -> Image.Image:
    image = zoom(as_seen(picture_of(shot, age)), 1.0 + 0.05 * age / shot.frames)
    if age < 66:
        shout(image, "YOU", age, (WIDTH / 2, HEIGHT / 2 + 95), 60)
    return image


def aim(shot: Shot, age: int) -> Image.Image:
    image = zoom(as_seen(picture_of(shot, age)), 2.0, (0.54, 0.44))
    write(image, "YOU", (806, 742), font(BLACK_FACE, 60))
    spoken = age - SPOKEN_AT["where-you-will-be"]
    if spoken >= 0:
        shout(image, "WHERE YOU'LL BE", spoken, (730, 440), 72, YELLOW, "rm")
    return image


def floor(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    spoken = age - SPOKEN_AT["no-accidents"]
    if spoken >= 0:
        shout(image, f"{timeline.ROBOTS} ROBOTS", spoken, (WIDTH - 80, HEIGHT - 180), 82, anchor="rm")
    if spoken >= 36:
        shout(image, "0 ACCIDENTS", spoken - 36, (WIDTH - 80, HEIGHT - 85), 82, YELLOW, "rm")
    return image


def closed(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    late = since(shot, age, timeline.MACHINE_CLOSES)
    if late >= 0:
        shout(image, "CLOSED", late, (320, HEIGHT - 80), 60, RED, "lm")
    return image


def night(shot: Shot, age: int) -> Image.Image:
    return zoom(as_seen(picture_of(shot, age)), 1.0 + 0.12 * age / shot.frames, (0.5, 0.46))


def stuck_picture(shot: Shot) -> Image.Image:
    return ImageEnhance.Color(night(SHOTS["night"], SHOTS["night"].frames)).enhance(0.75)


def stuck(shot: Shot, age: int) -> Image.Image:
    seed, bands, reach = (age, 14, 260) if age < 5 else (4, 5, 60)
    image = torn(stuck_picture(shot), seed, bands, reach, colours=10 if age < 5 else 4)
    numbered = age - SPOKEN_AT["third-version"] - 15
    if shot.name == "stuck" and numbered >= 0:
        shout(image, "3", numbered, NUMBER_PLACE, 420, YELLOW, "lb")
    return image


def earlier_version(shot: Shot, age: int) -> Image.Image:
    image = zoom(cover(picture_of(shot, age), (WIDTH, HEIGHT)), 1.45)
    write(image, shot.name[-1], NUMBER_PLACE, font(BLACK_FACE, 420), YELLOW, "lb")
    return white_flash(image, 0.6) if age == 0 else image


def whole_jump(shot: Shot, age: int) -> Image.Image:
    return zoom(grade(picture_of(shot, age)), 1.0 + 0.05 * age / shot.frames)


def cards(shot: Shot, age: int) -> Image.Image:
    return picture_of(shot, age)


def demo(shot: Shot, age: int) -> Image.Image:
    return zoom(picture_of(shot, age), 1.45, (0.5, 0.48))


def glimpse(shot: Shot, age: int) -> Image.Image:
    return zoom(picture_of(shot, age), 1.0 + 0.05 * age / shot.frames)


def end_card(shot: Shot, age: int) -> Image.Image:
    image = title_ground(1.02 + 0.05 * age / shot.frames)
    title_words(image, 1, YELLOW)
    signature(image, 1)
    return image


def sixth_take(shot: Shot, age: int) -> Image.Image:
    image = zoom(rejected(picture_of(shot, age)), 1.04)
    viewfinder(image, "STILL FILMING", START[shot.name] + age)
    shout(image, "TAKE 6", age, (WIDTH - 130, 180), 140, anchor="rm")
    return image


def black(_: Shot, __: int) -> Image.Image:
    return blank()


DRAWN = {"your-turn": board, "first-guess": board, "second-guess": board, "wrong-guess": board, "chase": chase,
         "aim": aim, "floor": floor, "closed": closed, "night": night, "stuck": stuck, "still-stuck": stuck,
         "flash-1": earlier_version, "flash-2": earlier_version, "whole-jump": whole_jump, "cards": cards,
         "demo": demo, "glimpse": glimpse, "end-card": end_card, "take-6": sixth_take, "black": black}
