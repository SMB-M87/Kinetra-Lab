"""Short 22, "Forty agents, forty destinations": Demo's Chaos, each agent to its own random point.

One idea: no two agents share a destination, and the randomness is seeded, so the same seed
gives the same chaos. The picture is Demo's own Chaos clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-chaos-clip", sc.DEMO_CROP)]

HOOK = ("FORTY AGENTS", "FORTY DESTINATIONS")
HEADER = sc.header("DEMO · CHAOS", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=90,
    hook="Forty agents, and every one of them is going somewhere else.",
    beats=[
        ("setup", ["Five pillars, forty agents. Each walks to a random point of its own, and when it gets there, "
                   "picks the next."],
         [sc.label("40 AGENTS", "5 pillars", "L0+0.6", "L0+3.4"),
          sc.label("OWN POINT EACH", "then the next", "L0+3.4", color="FIRE")]),
        ("lines", ["Every line is a route, and every crossing of two lines is a dodge that has to happen."],
         [sc.label("LINES = ROUTES", "every crossing, a dodge", "L0+0.6")]),
        ("seed", ["Random, but seeded: the same seed gives the same chaos, every time."],
         [sc.label("SEEDED", "the same chaos, every run", "L0+0.6")]),
    ],
    end="What would you measure in this mess?")

CAPTIONS = {}

CLAIMS = [
    dict(say="forty agents travel to random points between five pillars, each on its own",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Forty agents travel to random points between five pillars, "
                                                     "each on its own.")),
    dict(say="random points, seeded", quote=("labs/demo/README.md", "`RoamScript` (seeded random points of an area)",
                                             "Of the showcases only Chaos draws from the seed (its roaming points)")),
    dict(say="the lines are routes",
         quote=("tools/capture/src/scenes/scenes.cpp", "session starts, so their routes and velocity vectors show")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 350, "clip")
