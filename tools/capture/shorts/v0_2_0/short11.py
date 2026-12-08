"""Short 11, "I broke my own maze": Demo's Maze, and why its six agents keep meeting.

One idea: the maze is made to have loops. A depth-first maze links every cell by one path; five
openings add loops, so agents meet from both sides and a blocked corridor has a way around. The
picture is Demo's own Maze clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-maze-clip", sc.DEMO_CROP)]

HOOK = ("I BUILT A MAZE", "THEN I BROKE IT")
HEADER = sc.header("DEMO · MAZE", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=330,
    hook=["I built a maze for my agents.", 0.4, "Then I broke it. On purpose."],
    beats=[
        ("maze", ["It grows from one fixed seed, so it's the same maze every run.",
                  "And every cell has exactly one path to every other.", 0.3, "Boring."],
         [sc.label("ONE FIXED SEED", "the same maze every run", "L0+0.6", "L1"),
          sc.label("ONE PATH", "between any two cells", "L1+0.2", "L2+0.6")]),
        ("loops", ["So I knocked out five more walls.",
                   "Now agents run into each other from both sides,", "and a blocked corridor has a way around."],
         [sc.label("+ 5 OPENINGS", "loops, on purpose", "L0+0.4", color="FIRE")]),
        ("routes", ["Each line is one agent's route.", 0.3, "Watch them meet."],
         [sc.label("LINES = ROUTES", "one per agent", "L0+0.4")]),
    ],
    end="Would you have left the walls in?")

CAPTIONS = {}

CLAIMS = [
    dict(say="six agents shuttle across a labyrinth",
         quote=("labs/demo/README.md", "| Maze | Six agents shuttle across a labyrinth")),
    dict(say="one fixed seed, the same maze every run; depth-first, every cell linked by one path",
         quote=("labs/demo/src/world/scenarios.cpp",
                "/// A labyrinth from a constant seed, so the layout stays fixed: a depth-first maze, which",
                "/// links every cell by one path, plus openings that add loops, so agents meet from both")),
    dict(say="five more walls knocked out", quote=("labs/demo/src/world/scenarios.cpp",
                                                   "for (int opened = 0; opened < 5;)")),
    dict(say="loops let agents meet from both sides, and a blocked corridor has a way around",
         quote=("labs/demo/src/world/scenarios.cpp", "/// sides and a blocked corridor has a way around.")),
    dict(say="the lines are the agents' routes: a showcase starts in Debug Mode, which shows them",
         quote=("tools/capture/src/scenes/scenes.cpp", "session starts, so their routes and velocity vectors show")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 900, "clip")
