"""Short 25, "Fleet, old steering": Fleet twice, reciprocal avoidance above, legacy below.

Under legacy steering the agents seek points along their legs instead of tracking their slots,
and the arrows come apart where the fleets meet: over the measurement, agents stood more than
twice as far from their slots (0.76 units against 0.32).
"""
import showcases as sc

CAPTURES = sc.pair("demo", "fleet", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME FLEETS, OLD STEERING", "WATCH THE ARROWS")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=300,
    hook="Two fleets meet head-on. Below, my old steering breaks the formation.",
    beats=[
        ("setup", ["On top, each agent tracks its slot beside the lure. Below, legacy steering: it seeks one point "
                   "after another."], []),
        ("watch", ["Where they meet, the top arrows bend and close again. Below, they scatter, and straggle "
                   "back."],
         [sc.seam_label(STACK_Y, "SCATTER", "legacy steering seeks points", "L0+1.6", color="RED")]),
        ("numbers", ["Measured over thirty seeds, the old steering kept its agents more than twice as far from "
                     "their slots."],
         [sc.seam_label(STACK_Y, "0.76 vs 0.32", "units from the slot, old against new", "L0+1.0", color="FIRE")]),
    ],
    end="A tight formation, or a natural flock: which do you want in a game?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    dict(say="legacy steering seeks points along its legs instead of tracking its slot",
         quote=("labs/demo/README.md", "**Legacy steering** seeks a point and has no preferred velocity, so its "
                                       "agents keep their legs, to their assigned slots.")),
    dict(say="more than twice as far from their slots: 0.76 against 0.32 units",
         quote=("labs/demo/README.md", "the formation error is 0.32 against 0.76 units, +140 %",
                "30 seeds of 60 s")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
