"""Short 29, "Rally, old steering": Rally twice, reciprocal avoidance above, legacy below.

Under legacy steering the forty agents arrive at their block of slots in a heap that never
quite settles; above, the block fills and stands still.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "rally", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("FORTY AGENTS, OLD STEERING", "WATCH THEM PARK")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=560,
    hook="Forty agents park in a block. Below, my old steering can't make them stand still.",
    beats=[
        ("setup", ["On top, reciprocal avoidance. Below, legacy steering, where forces push agents apart."], []),
        ("watch", ["Both crowds weave through the pillars. On top, the block fills, and stands. Below, they keep "
                   "pushing each other out of their places."],
         [sc.seam_label(STACK_Y, "NEVER SETTLES", "pushing out of place", "L0+2.6", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
    ],
    end="Have you ever parked like the bottom crowd?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [sc.LEGACY_NUMBERS]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
