"""Short 15, "Twelve agents, one corridor": Demo's Corridor, two groups of six swap ends.

One idea: two groups pass through each other in a corridor without a plan for who goes first;
the showcase repeats on its own. The picture is Demo's own Corridor clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-corridor-clip", sc.DEMO_CROP)]

HOOK = ("TWELVE AGENTS, ONE CORRIDOR", "BOTH ENDS AT ONCE")
HEADER = sc.header("DEMO · CORRIDOR", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=110,
    hook="Twelve agents, one corridor, and both ends start at once.",
    beats=[
        ("setup", ["Two groups of six swap ends, through a corridor seven units wide and twenty-eight long."],
         [sc.label("6 + 6 SWAP ENDS", "7 units wide, 28 long", "L0+0.6")]),
        ("pass", ["Nobody decides who goes first. In the middle they slip between each other, each one dodging "
                  "only the agents it meets."],
         [sc.label("NO PLAN", "only the agents it meets", "L0+1.0", color="FIRE")]),
        ("again", ["Then a pause, and back again. A showcase repeats on its own, as long as you watch."],
         [sc.label("REPEATS", "no input needed", "L0+1.0")]),
    ],
    end="How many agents could this corridor take before it jams?")

CAPTIONS = {"Two groups of six swap ends, through a corridor seven units wide and twenty-eight long.":
            "Two groups of six swap ends, through a corridor 7 units wide and 28 long."}

CLAIMS = [
    dict(say="two groups of six swap ends through a corridor 7 units wide and 28 long",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Two groups of six swap ends through a corridor 7 units wide "
                                                     "and 28 long.")),
    dict(say="each avoids only its neighbours",
         quote=("external/Kinetra/docs/engine/navigation.md", "Cooperative neighbors share pairwise corrections "
                                                              "equally")),
    dict(say="a showcase repeats on its own", quote=("labs/demo/README.md", "so the motion repeats without input")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 400, "clip")
