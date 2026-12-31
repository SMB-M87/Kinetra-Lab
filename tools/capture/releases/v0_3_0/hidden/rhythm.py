from __future__ import annotations

from dataclasses import dataclass
from itertools import groupby

from . import timeline
from .timeline import ACTS, LINES, RATE, SHOTS, Act, at, ends, span, spoken, when

BAR = 4
RESTS_AFTER_THE_MACHINE = 3
LOUD = frozenset({"pulse", "bass", "drums", "guitar"})
THIN = frozenset({"pulse", "pad"})
HEART = frozenset({"pulse", "heart"})
RESTS_AFTER_THE_FLOOD = 4
OPENING, WORLDS, HAND, END = ACTS


@dataclass(frozen=True)
class Part:
    begin: float
    layers: frozenset[str]
    lands: bool = False


@dataclass(frozen=True)
class Piece:
    act: Act
    lift: int
    parts: tuple[Part, ...]
    stop: tuple[float, float]


@dataclass(frozen=True)
class Beat:
    at: float
    place: int
    part: Part
    under_the_voice: bool


@dataclass(frozen=True)
class Chord:
    at: float
    seconds: float
    place: int
    part: Part


def machine_stop() -> tuple[float, float]:
    begin = when("closed", timeline.MACHINE_CLOSES)
    return begin, begin + RESTS_AFTER_THE_MACHINE * WORLDS.beat / RATE


def flood_stop() -> tuple[float, float]:
    begin = when("hand", timeline.FLOOD_CHOSEN)
    return begin, begin + RESTS_AFTER_THE_FLOOD * HAND.beat / RATE


PIECES = (
    Piece(OPENING, 0, (
        Part(at("dive"), THIN, lands=True),
        Part(at("dive", 4 * OPENING.beat / RATE), THIN | {"bass"}),
        Part(at("dive", 8 * OPENING.beat / RATE), THIN | {"bass", "hats", "quick"}),
        Part(at("hero"), LOUD, lands=True),
        Part(at("take-4"), frozenset({"pulse", "bass"})),
        Part(at("grid"), LOUD, lands=True),
        Part(at("world-demo"), LOUD | {"hats"}, lands=True),
        Part(at("title"), THIN, lands=True),
    ), (at("freeze"), ends("freeze"))),
    Piece(WORLDS, 3, (
        Part(at("your-turn"), THIN | {"motif"}),
        Part(when("wrong-guess", timeline.PLAYER_DISC_LANDS), THIN),
        Part(at("chase"), frozenset({"pulse", "bass", "hats", "quick"})),
        Part(when("chase", timeline.TIME_SLOWS), THIN),
        Part(when("chase", timeline.TIME_GOES_ON), frozenset({"pulse", "bass", "hats", "quick"})),
        Part(at("floor"), THIN | {"bass", "quick"}),
        Part(machine_stop()[1], THIN | {"motif"}),
    ), machine_stop()),
    Piece(HAND, -5, (
        Part(at("hand"), HEART | {"pad", "sparse"}),
        Part(when("hand", timeline.HOME_SEEN), THIN | {"heart", "bass", "motif"}),
        Part(when("hand", timeline.HOME_SEEN + 3 * HAND.beat), THIN | {"bass", "motif", "wide"}),
        Part(when("hand", timeline.HAND_TAKES), HEART | {"held"}),
        Part(when("hand", timeline.HAND_PUTS_DOWN), THIN | {"bass", "quick"}),
        Part(flood_stop()[1], HEART | {"held", "sparse"}),
        Part(when("hand", timeline.FOOD_GIVEN), THIN | {"heart", "bass", "motif", "wide", "home"}),
    ), flood_stop()),
    Piece(END, 0, (
        Part(at("other-jump"), THIN | {"bass", "motif"}),
        Part(at("cards"), THIN),
        Part(at("alone-evo"), frozenset({"pulse", "bass", "hats", "quick"})),
        Part(at("end-card"), THIN | {"bass"}, lands=True),
        Part(at("take-6"), frozenset({"pulse", "bass"})),
    ), (at("take-6", SHOTS["take-6"].hit / RATE), ends("black"))),
)


def talking(begin: float, end: float) -> bool:
    return any(first < end and begin < last for first, last in map(spoken, LINES))


def beats(piece: Piece) -> list[Beat]:
    (first, last), long = span(piece.act), piece.act.beat / RATE
    begins = [round((part.begin - first) / long) for part in piece.parts]
    found = []
    for number in range(round((last - first) / long)):
        now = first + number * long
        if piece.stop[0] - long / 2 <= now < piece.stop[1] - long / 2:
            continue
        playing = max(place for place, begin in enumerate(begins) if begin <= number)
        found.append(Beat(now, number - begins[playing], piece.parts[playing], talking(now, now + long)))
    return found


def chords(piece: Piece) -> list[Chord]:
    long = piece.act.beat / RATE
    bars = [list(bar) for _, bar in groupby(beats(piece), lambda beat: (beat.part.begin, beat.place // BAR))]
    return [Chord(bar[0].at, bar[-1].at + long - bar[0].at, bar[0].place // BAR, bar[0].part) for bar in bars]
