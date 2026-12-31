from __future__ import annotations

from dataclasses import dataclass

RATE = 30
WIDTH, HEIGHT = 1920, 1080

FALLS = (8, 11, 14, 15, 18, 20, 47, 49, 53, 54, 59, 61, 68, 74, 83, 84, 86, 87, 91, 97, 100, 108, 110, 112, 113, 128,
         165, 167, 168, 169, 170, 172, 192)
SHORT_FALLS = (169, 170)
ROBOTS = 29
WORLDS = ("demo", "dotio", "i4sim", "reversi", "skatepark", "evo")
LEFT_ALONE = ("evo", "i4sim", "demo")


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
    "dive": Take("film-dive-clip", 154),
    "four": Take("film-take-four-clip", 47),
    "five": Take("film-take-five-clip", 83),
    "other-jump": Take("film-other-jump-clip", 130),
    "take-six": Take("film-take-six-clip", 85),
    **{f"world-{name}": Take(f"film-world-{name}-clip", 25 if name == "skatepark" else 22) for name in WORLDS},
    **{f"alone-{name}": Take(f"film-alone-{name}-clip", 44) for name in LEFT_ALONE},
    **{f"tile-{number}": Take(f"film-tile-{number}-clip", 38 if number in SHORT_FALLS else 39) for number in FALLS},
    "wrong-guess": Take("film-wrong-guess-clip", 240),
    "chase": Take("film-chase-clip", 154),
    "closed-machine": Take("film-closed-machine-clip", 330),
    "hand": Take("film-hand-clip", 630),
    "left-alone": Take("film-left-alone-clip", 44),
}
TILES = tuple(f"tile-{number}" for number in FALLS)

ACTS = (
    Act("the opening", 11, (
        ("into a mind", (
            Shot("dive", 154, ("dive",)),
        )),
        ("a clean jump", (
            Shot("hero", 66, ("five",), begin=3, hit=60),
            Shot("freeze", 55, ("five",), begin=69, still=54),
            Shot("take-4", 55, ("four",), begin=1, hit=43, still=9),
        )),
        ("what they hide", (
            Shot("grid", 154),
        )),
        ("six worlds", (
            *(Shot(f"world-{name}", 22, (f"world-{name}",)) for name in WORLDS),
            Shot("title", 66, ("five",), begin=69, still=65),
        )),
    )),
    Act("the worlds", 14, (
        ("Reversi", (
            Shot("your-turn", 80, ("wrong-guess",), begin=10),
            Shot("wrong-guess", 116, ("wrong-guess",), begin=90),
        )),
        ("Dotio", (
            Shot("chase", 154, ("chase",)),
        )),
        ("i4sim", (
            Shot("floor", 79, ("closed-machine",), begin=68),
            Shot("closed", 173, ("closed-machine",), begin=147),
        )),
    )),
    Act("the hand", 18, (
        ("Evo", (
            Shot("hand", 630, ("hand",)),
        )),
    )),
    Act("the end", 11, (
        ("another jump", (
            Shot("other-jump", 121, ("other-jump",), begin=4, hit=103),
        )),
        ("left alone", (
            Shot("cards", 44, ("left-alone",)),
            *(Shot(f"alone-{name}", 44, (f"alone-{name}",)) for name in LEFT_ALONE),
            Shot("end-card", 55),
            Shot("take-6", 77, ("take-six",), begin=7, hit=44),
            Shot("black", 22),
        )),
    )),
)
SHOTS = {shot.name: shot for act in ACTS for shot in act.shots()}

TAKE_FIVE_SHOWN = 25
GRID_FULL = 88
TITLE_BELLS = 1.02
TITLE_REVEALED = 17
WHITE_DISC_LANDS = 25
GUESS_SHOWN = 44
PLAYER_DISC_LANDS = 98
WHITE_TAKES_IT = 152
SHOTS_FIRED = (0, 4, 13, 24, 28, 127)
AIM_SHOWN = 28
TIME_SLOWS = 33
SHOT_LANDS = 142
PLANS_SHOWN = 148
MACHINE_CLOSES = 180
DETOUR_SHOWN = 200
HOME_SEEN = 57
HAND_COMES = 184
HAND_OPENS = 207
HAND_TAKES = 239
HAND_PUTS_DOWN = 273
HAND_OPENS_AGAIN = 316
FLOOD_CHOSEN = 342
WATER_FULL = 387
HAND_TURNS_TO_IT = 400
HAND_OPENS_KINDLY = 522
FOOD_GIVEN = 537
FIRST_BITE = 545
YOUNG_ONE_COMES = 566
JUMP_LEAVES = 26
CHILD_IS_BORN = 11
PRODUCT_IS_DONE = 17
CREDIT_SHOWN = 8

LINES = (
    Line("watch-this", "dive", 0.5, 0.76, "Watch this."),
    Line("effortless", "hero", 1.35, 0.67, "Effortless."),
    Line("take-five", "freeze", 0.3, 1.32, "That... was take five."),
    Line("four", "take-4", 0.35, 1.08, "Oh, I liked four."),
    Line("thirty-three", "grid", 0.25, 2.91, "In one minute, these four riders fell thirty-three times."),
    Line("never-supposed", "grid", 3.45, 1.58, "You were never supposed to see this."),
    Line("kinetra", "world-demo", 0.35, 2.08, "I'm Kinetra. I run these worlds.", until="world-reversi"),
    Line("hide-things", "title", 0.25, 1.37, "And I hide things from you."),
    Line("your-turn", "your-turn", 0.25, 0.70, "Your turn."),
    Line("next-move", "your-turn", 1.15, 1.45, "I already picked your next move."),
    Line("not-on-the-list", "wrong-guess", 0.55, 1.26, "That wasn't on my list."),
    Line("took-yours", "wrong-guess", 2.45, 1.07, "So I took yours."),
    Line("shooting-at-you", "chase", 0.25, 1.29, "You think I'm shooting at you."),
    Line("not-at-you", "chase", 2.15, 0.64, "I'm not."),
    Line("where-you-will-be", "chase", 3.4, 1.25, "I'm shooting where you'll be."),
    Line("no-accidents", "floor", 0.1, 2.23, "Twenty-nine robots. No accidents."),
    Line("closed-a-machine", "closed", 0.05, 1.26, "So I closed a machine."),
    Line("sorry", "closed", 2.85, 1.84, "Sorry. I wanted to see what they'd do."),
    Line("this-one", "hand", 0.15, 0.96, "Remember this one?"),
    Line("hungry", "hand", 1.45, 0.90, "It gets hungry."),
    Line("others-call", "hand", 3.55, 1.26, "It hears the others call."),
    Line("its-home", "hand", 5.35, 0.93, "This is its home."),
    Line("anything", "hand", 6.95, 1.21, "I could change anything."),
    Line("so-i-did", "hand", 11.4, 0.74, "So I did."),
    Line("oops", "hand", 12.8, 0.51, "Oops."),
    Line("in-the-game", "hand", 16.0, 1.23, "Relax. In the game..."),
    Line("yours", "hand", 17.9, 1.18, "...that hand is yours."),
    Line("looks-effortless", "other-jump", 0.25, 1.66, "So when something looks effortless..."),
    Line("what-i-cut", "other-jump", 2.75, 1.11, "...ask me what I cut."),
    Line("go-on", "cards", 0.3, 0.99, "Go on. Leave."),
    Line("be-fine", "alone-evo", 0.4, 0.82, "We'll be fine."),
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
