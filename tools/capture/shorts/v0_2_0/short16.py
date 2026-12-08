"""Short 16, "Corridor, old steering": Corridor twice, reciprocal avoidance above, legacy below.

Under legacy steering the two groups meet head-on in the middle of the corridor and push until
they squeeze through; above, they slip past each other.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "corridor", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME CORRIDOR, OLD STEERING", "WATCH THE MIDDLE")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=170,
    hook="Same corridor, same twelve agents. The bottom one runs my old steering.",
    beats=[
        ("setup", ["On top, reciprocal avoidance. Below, legacy steering, where forces push agents apart.",
                   sc.DEMO_AIDS_LINE],
         [sc.aids_label(STACK_Y, "demo", "L1", "L1+3.5")]),
        ("watch", ["In the middle, the top groups slip past each other. Below, they meet head-on, and push, until "
                   "they squeeze through."],
         [sc.seam_label(STACK_Y, "HEAD-ON", "legacy steering pushes", "L0+0.3", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
    ],
    end="Pushing through, or sharing the dodge: which looks more human to you?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [sc.DEMO_AIDS_CLAIM, sc.LEGACY_NUMBERS]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
