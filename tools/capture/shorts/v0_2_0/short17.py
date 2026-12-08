"""Short 17, "Two streets cross": Demo's Crossing, two groups of six at right angles.

One idea: the agents' routes are straight lines, so the crossing is settled by avoidance alone,
not by the plan. The picture is Demo's own Crossing clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-crossing-clip", sc.DEMO_CROP)]

HOOK = ("TWO STREETS, TWO GROUPS", "ONE CROSSING")
HEADER = sc.header("DEMO · CROSSING", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=60,
    hook="Two groups reach the same crossing at the same time.",
    beats=[
        ("setup", ["Two streets, nine units wide, cross between four blocks. One group of six drives each street."],
         [sc.label("2 STREETS × 6", "9 units wide", "L0+0.8")]),
        ("plan", ["Their routes are straight lines, right through each other. The plan settles nothing."],
         [sc.label("STRAIGHT ROUTES", "the plan ignores the others", "L0+0.6", color="FIRE")]),
        ("avoid", ["So it's all avoidance: each agent finds a gap in the other group, and threads through it."],
         [sc.label("FIND THE GAP", "avoidance alone", "L0+0.8")]),
    ],
    end="Should one group have priority, or is this fairer?")

CAPTIONS = {}

CLAIMS = [
    dict(say="two streets 9 units wide cross between four blocks, one group per street",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Two streets 9 units wide cross between four blocks; one group "
                                                     "per street drives across.")),
    dict(say="groups of six", quote=("labs/demo/README.md", "Two groups of six swap ends through a corridor, or cross "
                                                            "at right angles")),
    dict(say="their routes are straight", quote=("labs/demo/README.md", "Crossing and Circle plan straight routes")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 320, "clip")
