"""Short 14, "Guess which one is my old code: the door": Doorway twice, from the same step.

The first of the series *Guess which one is my old code*: A and B are the same showcase, one
under reciprocal avoidance and one under legacy steering (shorts.h), until the reveal says
which is which. Here the old code is below: in the door its agents jostle. The AIDS layer
shows every agent's trail and encounters.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "doorway", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("ONE OF THESE IS MY OLD CODE", "GUESS WHICH")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=170, reveal=2,
    hook=["One of these runs my old code.", 0.4, "Guess which."],
    beats=[
        # The groups meet in the door during this beat's second line.
        ("setup", ["Same door, same six agents, same start.", "Watch the door."], []),
        ("watch", ["Only the steering differs.", 1.0, "Got it?"], []),
        ("reveal", ["Bottom: my old code. In the door, they jostle.",
                    "Forces push them apart, and nobody shares the dodge.",
                    "Top: the new code. Each one takes half of every dodge."],
         [sc.seam_label(STACK_Y, "JOSTLE", "my old code in the door", "L0+0.4", color="RED")]),
        ("numbers", ["Over thirty seeds of every showcase, my old code bumped four times as often,",
                     "and finished a third fewer trips."],
         [sc.seam_label(STACK_Y, *sc.NUMBERS_LABEL, "L0+1.0", color="FIRE")]),
    ],
    end=["Did you guess right?", 0.3, "Be honest."])

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.LEGACY_NUMBERS,
    dict(say="under legacy steering the doorway's agents jostle",
         quote=("labs/demo/README.md", "the doorway's six agents jostle under legacy steering")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
