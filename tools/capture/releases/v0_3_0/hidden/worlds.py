from __future__ import annotations

from PIL import Image, ImageDraw

from . import timeline
from .footage import picture_of, places
from .motion import eased
from .opening import signature, title_ground, title_words
from .paint import (BLACK_FACE, BOLD_FACE, INK, RED, WHITE, YELLOW, arc_of_dots, as_seen, blank, font, grade, hidden, pointer,
                    popped, rejected, ringed, shout, sign, viewfinder, write, zoom)
from .timeline import HEIGHT, LINES, RATE, SHOTS, START, WIDTH, Shot

LIST_LEFT, LIST_RIGHT, LIST_TOP = 1548, 1888, 96
LINE = {line.key: line for line in LINES}
SPOKEN_AT = {line.key: round(line.after * RATE) for line in LINES}
SQUARES, SQUARES_HIGH = 8, 9.2
SQUARE = HEIGHT / SQUARES_HIGH
BOARD_LEFT, BOARD_TOP = WIDTH / 2 - 4 * SQUARE, HEIGHT / 2 - 4 * SQUARE
BOARD_COLOUR = (196, 206, 214)
UNDER_THE_PLAYER, OVER_THE_RING = 92, 104
LAUNCHER_NEARER = 0.05
SIGN_WITHIN = 180
CLOSER = 0.08
NAMED, UNNAMED, FADES = 161, 392, 14
NEAR_RING, SEES_THE_YOUNG = 170, 20
OVER_THE_CREATURE, BESIDE_THE_RING, WARMS = 92, 84, 45
HOME_NAMED = (570, 935)
HAND_COLOUR = (115, 230, 200)


def since(shot: Shot, age: int, picture: int) -> int:
    return shot.begin + age - picture


def list_entry(image: Image.Image, words: str, age: int, top: int, colour) -> None:
    shout(image, words, age, ((LIST_LEFT + LIST_RIGHT) / 2, top), 150, colour)


def list_of_moves(image: Image.Image, picture: int) -> None:
    middle, draw = (LIST_LEFT + LIST_RIGHT) / 2, ImageDraw.Draw(image)
    lowest = 750 if picture >= timeline.PLAYER_DISC_LANDS else 440
    draw.rounded_rectangle((LIST_LEFT, LIST_TOP, LIST_RIGHT, lowest), 18, fill=INK)
    write(image, "YOUR", (middle, 160), font(BLACK_FACE, 44))
    write(image, "NEXT MOVE", (middle, 212), font(BLACK_FACE, 44))
    taken = picture - timeline.WHITE_TAKES_IT
    if taken >= 0:
        draw.rounded_rectangle((LIST_LEFT + 26, 258, LIST_RIGHT - 26, 424), 14, fill=YELLOW)
        draw.text((middle, 341), "E2", font=font(BLACK_FACE, int(150 * popped(taken, 0.2))), fill=INK, anchor="mm")
    else:
        list_entry(image, "E2", picture - timeline.GUESS_SHOWN, 341, YELLOW)
    if picture >= timeline.PLAYER_DISC_LANDS:
        write(image, "YOU PLAYED", (middle, 530), font(BLACK_FACE, 44))
        list_entry(image, "F3", picture - timeline.PLAYER_DISC_LANDS, 650, RED)


def lettered(image: Image.Image) -> Image.Image:
    draw, face = ImageDraw.Draw(image), font(BLACK_FACE, 36)
    for place in range(SQUARES):
        middle = (place + 0.5) * SQUARE
        draw.text((BOARD_LEFT + middle, BOARD_TOP - 30), "ABCDEFGH"[place], font=face, fill=BOARD_COLOUR, anchor="mm")
        draw.text((BOARD_LEFT - 34, BOARD_TOP + middle), str(place + 1), font=face, fill=BOARD_COLOUR, anchor="mm")
    return image


def board(shot: Shot, age: int) -> Image.Image:
    nearer = (START[shot.name] + age - START["your-turn"]) / (START["chase"] - START["your-turn"])
    image = zoom(lettered(as_seen(picture_of(shot, age))), 1 + CLOSER * nearer, (0.5, 0))
    planned = since(shot, age, timeline.GUESS_SHOWN)
    if planned >= 0:
        hidden(image, "THE PLAN", planned)
        list_of_moves(image, shot.begin + age)
    return image


def dotio(shot: Shot, age: int) -> Image.Image:
    image, picture = as_seen(picture_of(shot, age)), shot.begin + age
    x, y = places("chase")[picture]
    shout(image, "YOU", age, (x, y + UNDER_THE_PLAYER), 60)
    aimed = picture - timeline.AIM_SHOWN
    if aimed < 0:
        return image
    hidden(image, "THE AIM", aimed)
    ring, spoken = places("chase", "ring.txt")[picture], picture - SPOKEN_AT["where-you-will-be"]
    if spoken >= 0:
        shout(image, "WHERE YOU'LL BE", spoken, (ring[0], ring[1] - OVER_THE_RING), 64, YELLOW, pop=0.06)
    return image


def floor(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    spoken = age - SPOKEN_AT["no-accidents"]
    if spoken >= 0:
        shout(image, f"{timeline.ROBOTS} ROBOTS", spoken, (64, 90), 58, anchor="lm")
    if spoken >= 36:
        shout(image, "0 ACCIDENTS", spoken - 36, (64, 156), 58, YELLOW, "lm")
    return image


def closed(shot: Shot, age: int) -> Image.Image:
    image = as_seen(picture_of(shot, age))
    late, turned = since(shot, age, timeline.MACHINE_CLOSES), since(shot, age, timeline.DETOUR_SHOWN)
    if late >= 0:
        x, y = places("closed-machine")[shot.begin + age]
        sign(image, "CLOSED", late, (max(x, SIGN_WITHIN), y - 190), 58)
    if turned >= 0:
        hidden(image, "THE DETOUR", turned)
    return image


def on_its_word(image: Image.Image, picture: int, key: str, file: str, colour=YELLOW) -> None:
    line = LINE[key]
    age, length = picture - SPOKEN_AT[key], round(line.seconds * RATE)
    place = places("hand", file)[picture]
    if age >= 0 and place[0] >= 0:
        ringed(image, place, 62, popped(age, 0.5), eased((length - age) / 8), colour)


def this_one(image: Image.Image, picture: int) -> None:
    x, y = places("hand", "creature.txt")[picture]
    if picture >= timeline.FOOD_GIVEN:
        gone = picture - timeline.YOUNG_ONE_COMES - SEES_THE_YOUNG
        back = min((picture - timeline.FOOD_GIVEN) / FADES, 1 - gone / FADES)
        if back > 0:
            ringed(image, (x, y), NEAR_RING, 1, eased(back))
        return
    put_down = picture - timeline.HAND_PUTS_DOWN
    age, seen = put_down if put_down >= 0 else picture - NAMED, eased(1 - (picture - UNNAMED) / FADES)
    if age < 0 or seen <= 0:
        return
    ringed(image, (x, y), 56, popped(age, 1.2 if put_down >= 0 else 0.6), seen)
    face = font(BLACK_FACE, int(46 * popped(age, 0.2)))
    if put_down >= 0:
        write(image, "THIS ONE", (x - BESIDE_THE_RING, y), face, YELLOW, "rm",
              eased(1 - (picture - timeline.HAND_OPENS_AGAIN + FADES) / FADES))
    elif picture < timeline.HAND_OPENS:
        write(image, "THIS ONE", (min(x, WIDTH - 150), y - OVER_THE_CREATURE), face, YELLOW, seen=seen)


def carried(image: Image.Image, picture: int) -> None:
    if timeline.HAND_TAKES <= picture < timeline.HAND_PUTS_DOWN:
        arc_of_dots(image, places("hand", "creature.txt")[picture], places("hand")[picture], HAND_COLOUR)


def hand(shot: Shot, age: int) -> Image.Image:
    picture = shot.begin + age
    image = as_seen(picture_of(shot, age), eased((picture - timeline.FOOD_GIVEN) / WARMS))
    on_its_word(image, picture, "hungry", "hunger.txt")
    on_its_word(image, picture, "others-call", "caller.txt", WHITE)
    home = picture - SPOKEN_AT["its-home"]
    if 0 <= home < timeline.HAND_OPENS - SPOKEN_AT["its-home"]:
        shout(image, "ITS HOME", home, HOME_NAMED, 84)
    carried(image, picture)
    this_one(image, picture)
    if picture >= timeline.HAND_COMES:
        pointer(image, places("hand")[picture])
    return image


def other_jump(shot: Shot, age: int) -> Image.Image:
    return zoom(grade(picture_of(shot, age)), 1.0 + 0.05 * age / shot.frames)


def cards(shot: Shot, age: int) -> Image.Image:
    return zoom(picture_of(shot, age), 1 + LAUNCHER_NEARER * age / shot.frames)


def end_card(shot: Shot, age: int) -> Image.Image:
    image = title_ground(1.02 + 0.05 * age / shot.frames)
    title_words(image, 1, YELLOW)
    signature(image, 1, "KINETRA LAB v0.3.0")
    write(image, "Made by Kinetra and a Karen", (WIDTH / 2, HEIGHT - 52), font(BOLD_FACE, 32),
          seen=min(1, max(0, age - timeline.CREDIT_SHOWN) / 8))
    return image


def sixth_take(shot: Shot, age: int) -> Image.Image:
    image, fallen = zoom(rejected(picture_of(shot, age)), 1.04), age - shot.hit
    viewfinder(image, "STILL FILMING", START[shot.name] + age)
    shout(image, "TAKE 6", age, (WIDTH - 90, 165), 112, anchor="rm")
    if fallen >= 2:
        shout(image, "FELL", fallen - 2, (130, HEIGHT - 170), 170, RED, "lm")
    return image


def black(_: Shot, __: int) -> Image.Image:
    return blank()


def left_alone(shot: Shot, age: int) -> Image.Image:
    return as_seen(picture_of(shot, age))


DRAWN = {"your-turn": board, "wrong-guess": board, "chase": dotio, "floor": floor, "closed": closed,
         "hand": hand, "other-jump": other_jump, "cards": cards,
         **{f"alone-{name}": left_alone for name in timeline.LEFT_ALONE},
         "end-card": end_card, "take-6": sixth_take, "black": black}
