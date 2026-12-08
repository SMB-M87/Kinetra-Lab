"""Short 19, "Circle, old steering": Circle twice, reciprocal avoidance above, legacy below.

Short 02 explains the Circle; this one shows it under legacy steering, where the sixteen agents
bunch up in the middle and come out late, against the spiral of reciprocal avoidance.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "circle", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SIXTEEN AGENTS, ONE CIRCLE", "NOW WITH OLD STEERING")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=190,
    hook="Sixteen agents cross one circle. Below, the same scene with my old steering.",
    beats=[
        ("setup", ["On top, reciprocal avoidance: each takes half of every dodge, and the jam turns into a spiral.",
                   "Below, legacy steering: forces push them apart."], []),
        ("numbers", ["Over thirty seeds of every showcase, the old steering touched more than four times as often, "
                     "and finished over a third fewer trips."],
         [sc.seam_label(STACK_Y, "4× THE TOUCHES", "and 37 % fewer trips a minute", "L0+1.0", color="FIRE")]),
        ("watch", ["Watch the bottom again: no spiral. They bunch up in the middle, and come out late."],
         [sc.seam_label(STACK_Y, "NO SPIRAL", "a knot in the middle", "L0+0.3", color="RED")]),
    ],
    end="Spiral or knot: which one would you ship?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.LEGACY_NUMBERS,
    dict(say="sixteen agents cross one circle", quote=("labs/demo/README.md", "| Circle, Bottleneck | Sixteen agents "
                                                                             "cross a circle")),
    dict(say="the spiral comes from reciprocal avoidance's passing preference",
         quote=("external/Kinetra/docs/engine/navigation.md", "A small right-hand passing preference starts near "
                                                              "forward neighbors")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
