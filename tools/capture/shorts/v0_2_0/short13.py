"""Short 13, "One door, two groups": Demo's Doorway, two groups of three through one opening.

One idea: no traffic light. Both groups go at once; each agent avoids its neighbours by taking
half of each dodge, and when all have arrived they turn together and go again. The picture is
Demo's own Doorway clip from the gallery, one leg and the pause, so it loops.
"""
import showcases as sc

CAPTURES = [("clip", "demo-doorway-clip", sc.DEMO_CROP)]

HOOK = ("TWO GROUPS, ONE DOOR", "NO TRAFFIC LIGHT")
HEADER = sc.header("DEMO · DOORWAY", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=70,
    hook=["Two groups. One door.", 0.4, "And I didn't give them a traffic light."],
    beats=[
        ("setup", ["Three agents on each side of a wall, and one opening.",
                   "Both groups go at the same moment. Nobody waits for a turn."],
         [sc.label("3 + 3 AGENTS", "one opening", "L0+0.6", "L1"),
          sc.label("SAME MOMENT", "nobody waits for a turn", "L1+0.2", color="FIRE")]),
        ("pass", ["In the door, each agent takes half of every dodge,",
                  "and trusts the other one to take the other half.", 0.3, "Polite. In a mathematical way."],
         [sc.label("HALF EACH", "every pair shares the dodge", "L0+0.8")]),
        ("again", ["When all six have arrived, they turn around together.", 0.3, "And do it all again."],
         [sc.label("TURN TOGETHER", "the showcase repeats on its own", "L0+0.6")]),
    ],
    end="Would you have put in a traffic light?")

CAPTIONS = {}

CLAIMS = [
    dict(say="two groups shuttle through one opening",
         quote=("labs/demo/README.md", "| Doorway | Two groups shuttle through one opening")),
    dict(say="three agents on each side", quote=("labs/demo/src/world/scenarios.cpp", "for (int row = 0; row < 3; ++row)")),
    dict(say="each takes half of every dodge",
         quote=("external/Kinetra/docs/engine/navigation.md", "Cooperative neighbors share pairwise corrections "
                                                              "equally")),
    dict(say="they turn together and repeat",
         quote=("labs/demo/README.md", "`ShuttleScript` (each agent cycles its stops, turning together or alone)",
                "so the motion repeats without input")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 220, "clip")
