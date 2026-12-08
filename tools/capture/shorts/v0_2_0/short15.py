"""Short 15, "Guess which one is my old code: the corridor": Corridor twice, from the same step.

Two groups of six swap ends through a corridor. Under legacy steering, here the upper clip,
they meet head-on in the middle and push until they squeeze through; under reciprocal
avoidance they slip past each other. The AIDS layer's pink rings mark the encounters.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "corridor", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("ONE OF THESE IS MY OLD CODE", "WATCH THE MIDDLE")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=170, reveal=2, old_on_top=True,
    hook=["Two groups meet in a corridor.", 0.3, "One of these runs my old code."],
    beats=[
        ("setup", ["Same corridor, same twelve agents, same start.", "A, or B?"], []),
        ("watch", ["Watch the middle.", 0.6, "One side slips past.", 0.3, "The other side... negotiates."], []),
        ("reveal", ["The pushy one, on top, is my old code.", "Forces shove them apart until they squeeze through.",
                    "Below: the new code. Everyone takes half of the dodge."],
         [sc.seam_label(STACK_Y, "HEAD-ON", "my old code pushes", "L0+0.4", color="RED", at="upper")]),
        ("aids", ["The pink rings are encounters: two agents that have noticed each other.", 0.3,
                  "Like eye contact in a hallway."],
         [sc.aids_label(STACK_Y, "demo", "L0+0.3", sub="pink rings: two agents meet")]),
    ],
    end="Which one walks more like people do?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.DEMO_AIDS_CLAIM,
    dict(say="two groups of six swap ends through a corridor",
         quote=("labs/demo/README.md", "| Corridor, Crossing | Two groups of six swap ends through a corridor")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
