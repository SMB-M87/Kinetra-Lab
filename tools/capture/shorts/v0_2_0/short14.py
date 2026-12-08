"""Short 14, "Same door, old steering": Doorway twice, reciprocal avoidance above, legacy below.

The first of the Demo comparisons: the same showcase from the same step, only the steering
differs (shorts.h). Above, today's reciprocal avoidance; below, legacy steering. Under legacy
steering the doorway's six agents jostle and fall behind.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "doorway", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME DOOR, OLD STEERING", "WATCH THE BOTTOM")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=170,
    hook="Same door, same agents, same start. The bottom one runs my old steering.",
    beats=[
        ("setup", ["On top, reciprocal avoidance: each agent takes half of every dodge.",
                   "Below, legacy steering: forces push the agents apart, and nobody shares the dodge.",
                   sc.DEMO_AIDS_LINE],
         [sc.aids_label(STACK_Y, "demo", "L2", "L2+3.5")]),
        ("watch", ["Watch the door. On top they slip through. Below, they jostle, and fall behind."],
         [sc.seam_label(STACK_Y, "JOSTLE", "legacy steering in the door", "L0+1.6", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
    ],
    end="Would you have kept the old one, for its character?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.DEMO_AIDS_CLAIM,
    sc.LEGACY_NUMBERS,
    dict(say="under legacy steering the doorway's agents jostle",
         quote=("labs/demo/README.md", "the doorway's six agents jostle under legacy steering")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
