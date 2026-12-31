from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path

RATE = 30
WIDTH, HEIGHT = 1920, 1080

FALLS = (8, 11, 14, 15, 18, 20, 47, 49, 53, 54, 59, 61, 68, 74, 83, 84, 86, 87, 91, 97, 100, 108, 110, 112, 113, 128,
         165, 167, 168, 169, 170, 172, 192)
SHORT_FALLS = (169, 170)
ROBOTS = 29
WALL = tuple((name, blob) for name, blob in
             json.loads((Path(__file__).parent / "wall.json").read_text(encoding="utf-8")))


@dataclass(frozen=True)
class Take:
    scene: str
    pictures: int


@dataclass(frozen=True)
class Shot:
    name: str
    frames: int
    takes: tuple[str, ...] = ()
    begin: int = 0
    hit: int | None = None
    still: int = 0

    def last_picture(self) -> int:
        return self.begin + self.frames - 1 - self.still


@dataclass(frozen=True)
class Line:
    key: str
    shot: str
    after: float
    seconds: float
    text: str
    until: str = ""


TAKES = {
    "one": Take("film-take-one-clip", 51),
    "two": Take("film-take-two-clip", 51),
    "three": Take("film-take-three-clip", 48),
    "four": Take("film-take-four-clip", 60),
    "five": Take("film-take-five-clip", 117),
    "rewind": Take("film-rewind-clip", 24),
    "six-at-once": Take("film-six-at-once-clip", 81),
    "whole-jump": Take("film-whole-jump-clip", 210),
    "take-six": Take("film-take-six-clip", 95),
    **{f"fall-{number}": Take(f"film-fall-{number}-clip", 39) for number in (47, 192, 11, 84)},
    **{f"tile-{number}": Take(f"film-tile-{number}-clip", 38 if number in SHORT_FALLS else 39) for number in FALLS},
    "dotio": Take("dotio-clip", 60),
    "i4sim": Take("i4sim-clip", 180),
    "reversi": Take("reversi-inside-clip", 439),
    "wrong-guess": Take("film-wrong-guess-clip", 510),
    "chase": Take("film-chase-clip", 450),
    "closed-machine": Take("film-closed-machine-clip", 600),
    "night": Take("film-night-clip", 360),
    "second-cut": Take("film-second-cut-clip", 120),
    "left-alone": Take("film-left-alone-clip", 480),
}
FIRST_CUT = "village"
TAKES[FIRST_CUT] = Take("", 800)
TILES = tuple(f"tile-{number}" for number in FALLS)

SCENES = (
    ("a clean jump", (
        Shot("hero", 117, ("five",)),
        Shot("freeze", 61, ("five",), begin=116, still=60),
        Shot("rewind", 24, ("rewind",)),
        Shot("take-1", 48, ("one",), hit=19),
        Shot("take-2", 51, ("one", "two"), hit=19),
        Shot("take-3", 45, ("three",), hit=28),
        Shot("take-4", 76, ("four",), hit=33, still=16),
    )),
    ("what they hide", (
        Shot("fall-1", 22, ("fall-47",), begin=11, hit=11),
        Shot("fall-2", 22, ("fall-192",), begin=11, hit=11),
        Shot("fall-3", 22, ("fall-11",), begin=11, hit=11),
        Shot("fall-4", 22, ("fall-84",), begin=11, hit=11),
        Shot("grid", 99),
        Shot("six", 96, ("six-at-once",), begin=6, hit=46, still=21),
        Shot("world-1", 24, ("dotio",), begin=15),
        Shot("world-2", 24, ("i4sim",), begin=60),
        Shot("world-3", 24, ("reversi",), begin=150),
        Shot("title", 126, ("five",), begin=116, still=125),
    )),
    ("Reversi", (
        Shot("your-turn", 82, ("wrong-guess",), begin=8),
        Shot("first-guess", 60, ("wrong-guess",), begin=116),
        Shot("second-guess", 50, ("wrong-guess",), begin=181),
        Shot("wrong-guess", 120, ("wrong-guess",), begin=324),
    )),
    ("Dotio", (
        Shot("chase", 102, ("chase",), begin=48),
        Shot("aim", 105, ("chase",), begin=239),
    )),
    ("i4sim", (
        Shot("floor", 87, ("closed-machine",), begin=30),
        Shot("closed", 158, ("closed-machine",), begin=160),
    )),
    ("Evo", (
        Shot("night", 144, ("night",), begin=60),
    )),
    ("the third version", (
        Shot("stuck", 144, ("night",), begin=204, still=143),
        Shot("flash-1", 15, (FIRST_CUT,), begin=119),
        Shot("flash-2", 15, ("second-cut",), begin=104),
        Shot("still-stuck", 75, ("night",), begin=204, still=74),
        Shot("wall", 240),
    )),
    ("the jump again", (
        Shot("whole-jump", 168, ("whole-jump",), hit=107),
    )),
    ("left alone", (
        Shot("cards", 120, ("left-alone",)),
        Shot("demo", 57, ("left-alone",), begin=122),
        Shot("glimpse", 36, ("left-alone",), begin=442),
        Shot("end-card", 75),
        Shot("take-6", 78, ("take-six",), begin=12),
        Shot("black", 21),
    )),
)
SHOTS = {shot.name: shot for _, shots in SCENES for shot in shots}

TAKE_FIVE_SHOWN = 25
NONE_SHOWN = 52
GRID_FULL = 68
TITLE_BELLS = 1.75
TITLE_REVEALED = 17
WHITE_DISC_LANDS = 25
FIRST_GUESS_SHOWN = 135
SECOND_GUESS_SHOWN = 195
PLAYER_DISC_LANDS = 360
WHITE_ANSWERS = 384
SHOTS_FIRED = {
    "chase": (53, 55, 67, 75, 91, 105, 123, 127, 139, 147),
    "aim": (240, 253, 256, 266, 283, 295, 300, 331),
}
MACHINE_CLOSES = 180
JUMP_LEAVES = 80
WALL_BEGINS_TO_MOVE = 22
WALL_ALL_SEEN = 132
WALL_DIMS = 176

LINES = (
    Line("watch-this", "hero", 0.35, 0.76, "Watch this."),
    Line("effortless", "hero", 3.0, 0.67, "Effortless."),
    Line("take-five", "freeze", 0.35, 1.32, "That... was take five."),
    Line("take-one", "take-1", 0.05, 0.64, "Take one."),
    Line("take-two", "take-2", 0.03, 1.53, "Take two. Same mistake."),
    Line("three", "take-3", 0.08, 0.52, "Three."),
    Line("four", "take-4", 1.25, 1.08, "Oh, I liked four."),
    Line("practice", "fall-1", 0.3, 1.75, "They practice where you can't see them.", until="fall-4"),
    Line("thirty-three", "fall-4", 22 / RATE - 0.35, 2.91,
         "In one minute, these four riders fell thirty-three times.", until="grid"),
    Line("never-supposed", "six", 0.12, 1.58, "You were never supposed to see this."),
    Line("welcome", "six", 2.15, 0.74, "You're welcome."),
    Line("kinetra", "world-1", 0.1, 2.08, "I'm Kinetra. I run these worlds.", until="world-3"),
    Line("hide-things", "title", 0.25, 1.37, "And I hide things from you."),
    Line("your-turn", "your-turn", 0.85, 1.46, "Your turn. Take your time."),
    Line("next-move", "first-guess", 0.08, 1.45, "It already picked your next move."),
    Line("one-after", "second-guess", 0.08, 1.17, "And the one after that."),
    Line("not-on-the-list", "wrong-guess", 2.0, 1.43, "Yours was not on the list."),
    Line("shooting-at-you", "chase", 0.35, 1.41, "You think they're shooting at you."),
    Line("not-at-you", "chase", 2.45, 0.70, "They're not."),
    Line("where-you-will-be", "aim", 0.75, 1.25, "They're shooting where you'll be."),
    Line("no-accidents", "floor", 0.35, 2.23, "Twenty-nine robots. No accidents."),
    Line("closed-a-machine", "closed", 0.05, 1.26, "So I closed a machine."),
    Line("sorry", "closed", 2.85, 1.84, "Sorry. I wanted to see what they'd do."),
    Line("anything", "night", 0.45, 1.71, "Down here I could change anything."),
    Line("i-wont", "night", 3.05, 0.63, "I won't."),
    Line("made-this-way", "stuck", 0.95, 1.31, "I was made this way too."),
    Line("third-version", "stuck", 2.75, 1.96, "This is the third version of this film."),
    Line("first-two", "still-stuck", 0.65, 1.41, "You don't want to see the first two."),
    Line("looks-effortless", "whole-jump", 0.3, 1.66, "So when something looks effortless..."),
    Line("what-i-cut", "whole-jump", 4.35, 1.11, "...ask me what I cut."),
    Line("go-on", "cards", 0.4, 0.99, "Go on. Leave."),
    Line("be-fine", "cards", 1.95, 0.82, "We'll be fine."),
    Line("take-six", "take-6", 0.1, 0.73, "Take six."),
)


def starts() -> dict[str, int]:
    first, found = 0, {}
    for shot in SHOTS.values():
        found[shot.name] = first
        first += shot.frames
    return found


START = starts()
FRAMES = sum(shot.frames for shot in SHOTS.values())
SECONDS = FRAMES / RATE


def at(shot: str, seconds: float = 0) -> float:
    return START[shot] / RATE + seconds


def when(shot: str, picture: int) -> float:
    return at(shot, (picture - SHOTS[shot].begin) / RATE)


def ends(shot: str) -> float:
    return at(shot, SHOTS[shot].frames / RATE)


def spoken(line: Line) -> tuple[float, float]:
    begin = at(line.shot, line.after)
    return begin, begin + line.seconds


def on_screen(frame: int) -> tuple[Shot, int]:
    shot = next(shot for shot in reversed(SHOTS.values()) if START[shot.name] <= frame)
    return shot, frame - START[shot.name]
