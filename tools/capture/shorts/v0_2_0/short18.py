"""Short 18, "Crossing, old steering": Crossing twice, reciprocal avoidance above, legacy below.

Under legacy steering one agent of the vertical group is caught on the corner of a block and
left behind while the others go on; above, both groups cross and arrive together.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "crossing", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME CROSSING, OLD STEERING", "WHO GETS LEFT BEHIND?")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=260,
    hook="Same crossing, same start. Below, my old steering leaves one behind.",
    beats=[
        ("setup", ["On top, reciprocal avoidance. Below, legacy steering, where forces push agents apart.",
                   sc.DEMO_AIDS_LINE],
         [sc.aids_label(STACK_Y, "demo", "L1", "L1+3.5")]),
        ("watch", ["Both groups cross. On top, everyone arrives together. Below, one agent is pushed onto the corner "
                   "of a block, and has to find its own way round."],
         [sc.seam_label(STACK_Y, "LEFT BEHIND", "pushed onto a corner", "L0+2.6", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
    ],
    end="Would you wait for the straggler?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [sc.DEMO_AIDS_CLAIM, sc.LEGACY_NUMBERS]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
