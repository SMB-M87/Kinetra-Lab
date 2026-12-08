"""Short 27, "Swarm, old steering": Swarm twice, reciprocal avoidance above, legacy below.

Under legacy steering the agents seek points along their legs instead of tracking their places,
and the swarm stretches out behind the lure; over the measurement, agents stood more than twice
as far from their slots.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "swarm", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME SWARM, OLD STEERING", "WATCH IT STRETCH")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=240,
    hook="Same swarm, same lure. Below, my old steering stretches it out.",
    beats=[
        ("setup", ["On top, each agent tracks its place beside the lure. Below, legacy steering seeks one point "
                   "after another."], []),
        ("watch", ["The top swarm stays a tight ball. The bottom one strings out behind the lure, like a comet's "
                   "tail."],
         [sc.seam_label(STACK_Y, "COMET TAIL", "legacy steering lags behind", "L0+1.8", color="RED")]),
        ("numbers", ["Measured over thirty seeds, the old steering kept its agents more than twice as far from "
                     "their places."],
         [sc.seam_label(STACK_Y, "0.76 vs 0.32", "units from the slot, old against new", "L0+1.0", color="FIRE")]),
    ],
    end="Ball or comet: which swarm looks more alive to you?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    dict(say="legacy steering seeks points along its legs instead of tracking its place",
         quote=("labs/demo/README.md", "**Legacy steering** seeks a point and has no preferred velocity, so its "
                                       "agents keep their legs, to their assigned slots.")),
    dict(say="more than twice as far from their slots",
         quote=("labs/demo/README.md", "the formation error is 0.32 against 0.76 units, +140 %")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
