"""Short 21, "Two fleets, head-on": Demo's Fleet, two arrow formations on one oval.

One idea: each agent follows a slot beside a moving lure, steering for the slot's own velocity
and closing on its place, and the two fleets meet head-on twice a lap. The picture is Demo's own
Fleet clip from the gallery, in which they meet once.
"""
import showcases as sc

CAPTURES = [("clip", "demo-fleet-clip", sc.DEMO_CROP)]

HOOK = ("TWO FLEETS, ONE TRACK", "OPPOSITE DIRECTIONS")
HEADER = sc.header("DEMO · FLEET", "the lab's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=140,
    hook=["Two fleets. One track.", 0.3, "Opposite directions."],
    beats=[
        ("setup", ["Two arrows of six agents go round one oval. Twice a lap, they meet head-on.",
                   0.3, "I designed it that way. Sorry."],
         [sc.label("2 × 6 AGENTS", "one oval, opposite ways", "L0+0.6")]),
        ("slots", ["Each agent has a slot beside a moving lure.",
                   "It steers with the slot's speed, plus a pull back to its place."],
         [sc.label("FOLLOW THE SLOT", "its speed, plus a pull to its place", "L1+0.2")]),
        ("meet", ["So when they meet, they give way,", 0.3, "and close ranks behind. Like nothing happened."],
         [sc.label("CLOSE RANKS", "the formation comes back", "L1+0.2", color="FIRE")]),
    ],
    end="Which fleet should have right of way?")

CAPTIONS = {}

CLAIMS = [
    dict(say="two arrow formations of six travel one oval in opposite directions and meet head-on twice a lap",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Two arrow formations of six travel one oval in opposite "
                                                     "directions, meet head-on twice")),
    dict(say="each steers with its slot's velocity plus a pull back to its place",
         quote=("labs/demo/README.md", "the slot's own velocity plus `tracking_gain` (2 per second) times the offset")),
    dict(say="the clip shows them meet", quote=("tools/capture/src/scenes/scenes.cpp", "Fleet's formations meet once")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 350, "clip")
