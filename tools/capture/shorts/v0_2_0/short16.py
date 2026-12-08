"""Short 16, "Guess which one is my old code: the crossing": Crossing twice, from the same step.

Two groups of six cross at right angles. Under legacy steering, here the lower clip, one agent
is pushed onto the corner of a block and left behind while the others go on; under reciprocal
avoidance both groups cross and arrive together. The AIDS layer's grey trails show the detour.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "crossing", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("ONE OF THESE IS MY OLD CODE", "WHO GETS LEFT BEHIND?")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=260, reveal=2,
    hook=["Two groups cross. One of them leaves somebody behind.", 0.3, "Which one is my old code?"],
    beats=[
        ("setup", ["Same crossing, same agents, same start.", "Only the steering differs."], []),
        ("watch", ["Count them as they arrive.", 1.2, "One's missing."], []),
        ("reveal", ["Bottom: my old code. It pushed one agent onto the corner of a block,",
                    "and left it to find its own way round.", "Top: the new code. Everyone arrives together."],
         [sc.seam_label(STACK_Y, "LEFT BEHIND", "pushed onto a corner", "L0+0.4", color="RED")]),
        ("aids", ["The grey trails show where each one has been.", 0.3, "Including the scenic route."],
         [sc.aids_label(STACK_Y, "demo", "L0+0.3")]),
    ],
    end="Would you have waited for the straggler?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.DEMO_AIDS_CLAIM,
    dict(say="two groups of six cross at right angles",
         quote=("labs/demo/README.md", "| Corridor, Crossing | Two groups of six swap ends through a corridor, or "
                                       "cross at right angles")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
