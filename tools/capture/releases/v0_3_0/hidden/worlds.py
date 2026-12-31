from __future__ import annotations

from PIL import Image, ImageDraw, ImageEnhance

from . import timeline
from .footage import picture_of, places
from .motion import eased
from .opening import signature, title_ground, title_words
from .paint import (BLACK_FACE, INK, MIDDLE, RED, WHITE, YELLOW, blank, card, cover, font, grade, hidden, pointer,
                    rejected, shout, viewfinder, white_flash, write, zoom)
from .timeline import HEIGHT, LINES, RATE, SHOTS, START, WIDTH, Shot

NEUTRAL = (1, 1, 1)
LIST_LEFT, LIST_RIGHT, LIST_TOP = 1548, 1888, 96
SPOKEN_AT = {line.key: round(line.after * RATE) for line in LINES}
SQUARES, SQUARES_HIGH = 8, 9.2
SQUARE = HEIGHT / SQUARES_HIGH
BOARD_LEFT, BOARD_TOP = WIDTH / 2 - 4 * SQUARE, HEIGHT / 2 - 4 * SQUARE
BOARD_COLOUR = (196, 206, 214)
CLOSER, CLOSER_FROM, CLOSER_UNTIL = 0.08, 20, 140
BRIGHTER = tuple(round(255 * (value / 255) ** 0.72) for value in range(256)) * 3


def as_seen(image: Image.Image) -> Image.Image:
    return grade(image, 1.12, 1.05, NEUTRAL)


def since(shot: Shot, age: int, picture: int) -> int:
    return shot.begin + age - picture


def list_entry(image: Image.Image, words: str, age: int, top: int, colour) -> None:
    shout(image, words, age, ((LIST_LEFT + LIST_RIGHT) / 2, top), 150, colour)


def list_of_moves(image: Image.Image, picture: int) -> None:
    middle = (LIST_LEFT + LIST_RIGHT) / 2
    lowest = (440, 600, 910)[(picture >= timeline.SECOND_GUESS_SHOWN) + (picture >= timeline.PLAYER_DISC_LANDS)]
    ImageDraw.Draw(image).rounded_rectangle((LIST_LEFT, LIST_TOP, LIST_RIGHT, lowest), 18, fill=INK)
    write(image, "YOUR", (middle, 160), font(BLACK_FACE, 44), anchor="mm")
    write(image, "NEXT MOVES", (middle, 212), font(BLACK_FACE, 44), anchor="mm")
    list_entry(image, "E2", picture - timeline.FIRST_GUESS_SHOWN, 350, YELLOW)
    if picture >= timeline.SECOND_GUESS_SHOWN:
        list_entry(image, "E1", picture - timeline.SECOND_GUESS_SHOWN, 510, YELLOW)
    if picture >= timeline.PLAYER_DISC_LANDS:
        write(image, "YOU PLAYED", (middle, 700), font(BLACK_FACE, 44))
        list_entry(image, "F3", picture - timeline.PLAYER_DISC_LANDS, 820, RED)


def lettered(image: Image.Image) -> Image.Image:
    draw, face = ImageDraw.Draw(image), font(BLACK_FACE, 36)
    for place in range(SQUARES):
        middle = (place + 0.5) * SQUARE
        draw.text((BOARD_LEFT + middle, BOARD_TOP - 30), "ABCDEFGH"[place], font=face, fill=BOARD_COLOUR, anchor="mm")
        draw.text((BOARD_LEFT - 34, BOARD_TOP + middle), str(place + 1), font=face, fill=BOARD_COLOUR, anchor="mm")
    return image


def board(shot: Shot, age: int) -> Image.Image:
    seen = START[shot.name] + age - START["your-turn"]
    nearer = eased((seen - CLOSER_FROM) / (CLOSER_UNTIL - CLOSER_FROM))
    image = zoom(lettered(as_seen(picture_of(shot, age))), 1 + CLOSER * nearer, (0.5, 0))
    planned = since(shot, age, timeline.FIRST_GUESS_SHOWN)
    if planned >= 0:
        hidden(image, "THE PLAN", planned)
        list_of_moves(image, shot.begin + age)
    return image


def chase(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    x, y = places("chase")[shot.begin + age]
    shout(image, "YOU", age, (x, y + 78), 60)
    return image


def aim(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    x, y = places("chase")[shot.begin + age]
    write(image, "YOU", (x, y + 112), font(BLACK_FACE, 60))
    hidden(image, "THE AIM", age)
    spoken = age - SPOKEN_AT["where-you-will-be"]
    if spoken >= 0:
        shout(image, "WHERE YOU'LL BE", spoken, (x - 72, y - 236), 68, YELLOW, "rm", pop=0.06)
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
    late, turned = since(shot, age, timeline.MACHINE_CLOSES), since(shot, age, timeline.DETOUR_SHOWN)
    if late >= 0:
        x, y = places("closed-machine")[shot.begin + age]
        shout(image, "CLOSED", late, (x, y - 150), 58, RED, pop=0.15)
    if turned >= 0:
        hidden(image, "THE DETOUR", turned)
    return image


def camp(picture: int) -> Image.Image:
    shot = SHOTS["night"]
    age = picture - shot.begin
    image = as_seen(picture_of(shot, age)).point(BRIGHTER)
    pointer(image, places("night")[picture])
    return zoom(image, 1.0 + 0.05 * age / shot.frames, (0.5, 0.46))


def night(shot: Shot, age: int) -> Image.Image:
    image = camp(shot.begin + age)
    shout(image, "EVO", age, (96, HEIGHT - 150), 170, anchor="lm")
    return image


def stop(_: Shot, age: int) -> Image.Image:
    last = SHOTS["night"].last_picture()
    image = zoom(camp(last), 1 + 0.035 * min(1, age / 6) + 0.0004 * age)
    image = ImageEnhance.Brightness(ImageEnhance.Color(image).enhance(max(0.0, 1 - age / 5))).enhance(0.72)
    draw, (x, y) = ImageDraw.Draw(image), MIDDLE
    for left in (x - 74, x + 20):
        draw.rectangle((left, y - 90, left + 54, y + 90), fill=WHITE)
    return white_flash(image, 0.7) if age == 0 else image


def earlier_version(shot: Shot, age: int) -> Image.Image:
    by, centre = {"version-1": (1.0, (0.5, 0.5)), "version-2": (1.6, (0.5, 0.42))}[shot.name]
    image = zoom(cover(picture_of(shot, age), (WIDTH, HEIGHT)), by, centre)
    card(image, f"VERSION {shot.name[-1]}", age)
    return white_flash(image, 0.4) if age == 0 else image


def whole_jump(shot: Shot, age: int) -> Image.Image:
    return zoom(grade(picture_of(shot, age)), 1.0 + 0.05 * age / shot.frames)


def as_filmed(shot: Shot, age: int) -> Image.Image:
    return picture_of(shot, age)


def end_card(shot: Shot, age: int) -> Image.Image:
    image = title_ground(1.02 + 0.05 * age / shot.frames)
    title_words(image, 1, YELLOW)
    signature(image, 1, "KINETRA LAB v0.3.0")
    return image


def sixth_take(shot: Shot, age: int) -> Image.Image:
    image, fallen = zoom(rejected(picture_of(shot, age)), 1.04), age - shot.hit
    viewfinder(image, "STILL FILMING", START[shot.name] + age)
    shout(image, "TAKE 6", age, (WIDTH - 130, 180), 140, anchor="rm")
    if fallen >= 2:
        shout(image, "FELL", fallen - 2, (130, HEIGHT - 170), 170, RED, "lm")
    return image


def black(_: Shot, __: int) -> Image.Image:
    return blank()


DRAWN = {"your-turn": board, "first-guess": board, "second-guess": board, "wrong-guess": board, "chase": chase,
         "aim": aim, "floor": floor, "closed": closed, "night": night, "stop": stop, "version-1": earlier_version,
         "version-2": earlier_version, "whole-jump": whole_jump, "cards": as_filmed,
         **{lab: as_filmed for lab in timeline.LABS}, "end-card": end_card, "take-6": sixth_take, "black": black}
