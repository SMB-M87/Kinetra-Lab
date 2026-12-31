from __future__ import annotations

from dataclasses import dataclass

RATE = 30
WIDTH, HEIGHT = 1920, 1080

FALLS = (8, 11, 14, 15, 18, 20, 47, 49, 53, 54, 59, 61, 68, 74, 83, 84, 86, 87, 91, 97, 100, 108, 110, 112, 113, 128,
         165, 167, 168, 169, 170, 172, 192)
SHORT_FALLS = (169, 170)
ROBOTS = 29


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


@dataclass(frozen=True)
class Act:
    name: str
    beat: int
    scenes: tuple[tuple[str, tuple[Shot, ...]], ...]

    def shots(self) -> tuple[Shot, ...]:
        return tuple(shot for _, shots in self.scenes for shot in shots)


TAKES = {
    "four": Take("film-take-four-clip", 60),
    "five": Take("film-take-five-clip", 117),
    "six-at-once": Take("film-six-at-once-clip", 81),
    "whole-jump": Take("film-whole-jump-clip", 210),
    "take-six": Take("film-take-six-clip", 85),
    **{f"fall-{number}": Take(f"film-fall-{number}-clip", 39) for number in (47, 192, 11, 84)},
    **{f"tile-{number}": Take(f"film-tile-{number}-clip", 38 if number in SHORT_FALLS else 39) for number in FALLS},
    "wrong-guess": Take("film-wrong-guess-clip", 360),
    "chase": Take("film-chase-clip", 240),
    "closed-machine": Take("film-closed-machine-clip", 330),
    "night": Take("film-night-clip", 180),
    "left-alone": Take("film-left-alone-clip", 255),
}
TILES = tuple(f"tile-{number}" for number in FALLS)

ACTS = (
    Act("the opening", 11, (
        ("a clean jump", (
            Shot("hero", 110, ("five",), begin=7),
            Shot("freeze", 66, ("five",), begin=116, still=65),
            Shot("take-4", 88, ("four",), hit=33, still=28),
        )),
        ("what they hide", (
            Shot("fall-1", 22, ("fall-47",), begin=11, hit=11),
            Shot("fall-2", 22, ("fall-192",), begin=11, hit=11),
            Shot("fall-3", 22, ("fall-11",), begin=11, hit=11),
            Shot("fall-4", 22, ("fall-84",), begin=11, hit=11),
            Shot("grid", 88),
            Shot("six", 88, ("six-at-once",), begin=8, hit=44, still=15),
            Shot("world-1", 33, ("chase",), begin=20),
            Shot("world-2", 33, ("closed-machine",), begin=5),
            Shot("world-3", 22, ("wrong-guess",), begin=12),
            Shot("title", 88, ("five",), begin=116, still=87),
        )),
    )),
    Act("the worlds", 14, (
        ("Reversi", (
            Shot("your-turn", 82, ("wrong-guess",), begin=8),
            Shot("first-guess", 78, ("wrong-guess",), begin=90),
            Shot("second-guess", 62, ("wrong-guess",), begin=168),
            Shot("wrong-guess", 114, ("wrong-guess",), begin=230),
        )),
        ("Dotio", (
            Shot("chase", 112, ("chase",), begin=8),
            Shot("aim", 112, ("chase",), begin=120),
        )),
        ("i4sim", (
            Shot("floor", 79, ("closed-machine",), begin=68),
            Shot("closed", 173, ("closed-machine",), begin=147),
        )),
    )),
    Act("the hand", 18, (
        ("Evo", (
            Shot("night", 144, ("night",), begin=10),
        )),
    )),
    Act("the end", 11, (
        ("the jump again", (
            Shot("whole-jump", 176, ("whole-jump",), begin=8, hit=99),
        )),
        ("left alone", (
            Shot("cards", 66, ("left-alone",)),
            Shot("lab-1", 33, ("left-alone",), begin=80),
            Shot("lab-2", 33, ("left-alone",), begin=125),
            Shot("lab-3", 33, ("left-alone",), begin=170),
            Shot("lab-4", 33, ("left-alone",), begin=215),
            Shot("end-card", 88),
            Shot("take-6", 77, ("take-six",), begin=7, hit=44),
            Shot("black", 22),
        )),
    )),
)
SHOTS = {shot.name: shot for act in ACTS for shot in act.shots()}
LABS = ("lab-1", "lab-2", "lab-3", "lab-4")

TAKE_FIVE_SHOWN = 25
NONE_SHOWN = 50
GRID_FULL = 68
TITLE_BELLS = 1.75
TITLE_REVEALED = 17
WHITE_DISC_LANDS = 25
FIRST_GUESS_SHOWN = 109
SECOND_GUESS_SHOWN = 182
PLAYER_DISC_LANDS = 266
WHITE_ANSWERS = 290
SHOTS_FIRED = {
    "chase": (14, 18, 24, 45, 48, 69, 72, 93, 96, 98, 118),
    "aim": (123, 128, 206, 218),
}
MACHINE_CLOSES = 180
DETOUR_SHOWN = 200
HAND_OPENS = 42
HAND_CHANGES = 70
HAND_LETS_GO = 116
JUMP_LEAVES = 80
CREDIT_SHOWN = 8

LINES = (
    Line("watch-this", "hero", 0.35, 0.76, "Watch this."),
    Line("effortless", "hero", 2.8, 0.67, "Effortless."),
    Line("take-five", "freeze", 0.35, 1.32, "That... was take five."),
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
    Line("no-accidents", "floor", 0.1, 2.23, "Twenty-nine robots. No accidents."),
    Line("closed-a-machine", "closed", 0.05, 1.26, "So I closed a machine."),
    Line("sorry", "closed", 2.85, 1.84, "Sorry. I wanted to see what they'd do."),
    Line("anything", "night", 0.45, 1.71, "Down here I could change anything."),
    Line("i-wont", "night", 3.0, 0.63, "I won't."),
    Line("looks-effortless", "whole-jump", 0.2, 1.66, "So when something looks effortless..."),
    Line("what-i-cut", "whole-jump", 4.35, 1.11, "...ask me what I cut."),
    Line("go-on", "cards", 0.3, 0.99, "Go on. Leave."),
    Line("be-fine", "lab-1", 0.15, 0.82, "We'll be fine.", until="lab-2"),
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


def span(act: Act) -> tuple[float, float]:
    shots = act.shots()
    return at(shots[0].name), ends(shots[-1].name)


def on_screen(frame: int) -> tuple[Shot, int]:
    shot = next(shot for shot in reversed(SHOTS.values()) if START[shot.name] <= frame)
    return shot, frame - START[shot.name]
