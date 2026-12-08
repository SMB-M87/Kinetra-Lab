"""Short 11, "A maze with loops on purpose": Demo's Maze, and why its six agents keep meeting.

One idea: the maze is made to have loops. A depth-first maze links every cell by one path; five
openings add loops, so agents meet from both sides and a blocked corridor has a way around. The
picture is Demo's own Maze clip from the gallery, with the agents' routes.
"""
import showcases as sc

CAPTURES = [("clip", "demo-maze-clip", sc.DEMO_CROP)]

HOOK = ("SIX AGENTS, ONE MAZE", "LOOPS ON PURPOSE")
HEADER = sc.header("DEMO · MAZE", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=330,
    hook="Six agents cross a maze, and their routes keep running into each other. That's on purpose.",
    beats=[
        ("maze", ["This maze grows from one fixed seed: a depth-first maze, which links every cell by exactly one "
                  "path.",
                  "Then I knock out five more walls."],
         [sc.label("ONE FIXED SEED", "the same maze on every run", "L0+0.8", "L1"),
          sc.label("+ 5 OPENINGS", "loops, on purpose", "L1+0.2", color="FIRE")]),
        ("why", ["The loops make agents meet from both sides, and give a blocked corridor a way around."],
         [sc.label("WHY LOOPS", "a blocked corridor has a way around", "L0+0.5")]),
        ("routes", ["Each line is one agent's route. Each plans its own, and dodges the others on the way."],
         [sc.label("LINES = ROUTES", "each agent plans its own", "L0+0.4")]),
    ],
    end="Would you have built it with loops, or without?")

CAPTIONS = {}

CLAIMS = [
    dict(say="six agents shuttle across a labyrinth",
         quote=("labs/demo/README.md", "| Maze | Six agents shuttle across a labyrinth")),
    dict(say="the maze grows from one fixed seed, depth-first, every cell linked by one path",
         quote=("labs/demo/src/world/scenarios.cpp",
                "/// A labyrinth from a constant seed, so the layout stays fixed: a depth-first maze, which",
                "/// links every cell by one path, plus openings that add loops, so agents meet from both")),
    dict(say="five more openings", quote=("labs/demo/src/world/scenarios.cpp", "for (int opened = 0; opened < 5;)")),
    dict(say="loops let agents meet from both sides, and a blocked corridor has a way around",
         quote=("labs/demo/src/world/scenarios.cpp", "/// sides and a blocked corridor has a way around.")),
    dict(say="the lines are the agents' routes: a showcase starts in Debug Mode, which shows them",
         quote=("tools/capture/src/scenes/scenes.cpp", "session starts, so their routes and velocity vectors show")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 900, "clip")
