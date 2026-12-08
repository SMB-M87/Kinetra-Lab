"""Short 25, "Guess which one is my old code: the parking lot": Rally twice, from the same step.

Under legacy steering, here the upper clip, the forty agents arrive at their block of slots in a
heap that never quite settles; under reciprocal avoidance the block fills and stands still.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "rally", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("FORTY AGENTS PARK", "ONE CROWD IS MY OLD CODE")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=560, reveal=2, old_on_top=True,
    hook=["Forty agents try to park.", 0.3, "One crowd runs my old code."],
    beats=[
        ("setup", ["Same pillars, same slots, same start.", "Guess which one."], []),
        ("watch", ["Both weave through the pillars.", "Then one block fills up, and stands still.", 0.4,
                   "The other one... doesn't."], []),
        ("reveal", ["The restless one, on top, is my old code.", "Forces keep pushing them out of their places.",
                    "Below, the new code parks, and stays parked."],
         [sc.seam_label(STACK_Y, "NEVER SETTLES", "my old code, still pushing", "L0+0.4", color="RED", at="upper")]),
        ("numbers", ["Over thirty seeds of every showcase, my old code bumped four times as often,",
                     "and finished a third fewer trips."],
         [sc.seam_label(STACK_Y, *sc.NUMBERS_LABEL, "L0+1.0", color="FIRE")]),
    ],
    end="Ever parked like the top crowd?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.LEGACY_NUMBERS,
    dict(say="forty agents cross between six pillars to a block of slots",
         quote=("labs/demo/README.md", "| Rally | Forty agents cross between six pillars to a block of slots")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
