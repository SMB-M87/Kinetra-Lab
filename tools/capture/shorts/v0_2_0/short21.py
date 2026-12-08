"""Short 21, "Bottleneck, old steering": Bottleneck twice, reciprocal avoidance above, legacy below.

Under legacy steering the crowd piles up at the exit and the last agents are still squeezing
through when the group above is already across.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "bottleneck", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SAME EXIT, OLD STEERING", "WHO GETS OUT FIRST?")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=230,
    hook="Same room, same exit. Below, my old steering piles them up at the door.",
    beats=[
        ("setup", ["On top, reciprocal avoidance. Below, legacy steering, where forces push agents apart."], []),
        ("watch", ["On top, they funnel out two by two. Below, they press against the door, and the last ones are "
                   "still squeezing through when the top group is across."],
         [sc.seam_label(STACK_Y, "PILE-UP", "pressing at the door", "L0+2.0", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
    ],
    end="Ever been in the bottom crowd, at a concert exit?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [sc.LEGACY_NUMBERS]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
