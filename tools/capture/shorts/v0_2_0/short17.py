"""Short 17, "Guess which one is my old code: the circle": Circle twice, from the same step.

Short 02 explains the Circle; this one shows it under legacy steering, here the upper clip,
where the sixteen agents bunch up in the middle and come out late, against the spiral of
reciprocal avoidance.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "circle", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("SIXTEEN AGENTS, ONE CIRCLE", "WHICH ONE IS MY OLD CODE?")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=190, reveal=2, old_on_top=True,
    hook=["Sixteen agents cross one circle.", 0.3, "One of these is my old code."],
    beats=[
        # The crowds reach the middle as this beat's second line begins, and again during the reveal.
        ("setup", ["Everyone heads for the far side, through the middle.", "One crowd turns into a spiral.", 0.4,
                   "The other, into a knot."], []),
        ("watch", ["Which one is my old code?", 1.0, "Last chance."], []),
        ("reveal", ["The knot, on top, is my old code. Forces push them apart, and nobody shares the dodge.",
                    "The spiral is the new code: everyone keeps a little to the right."],
         [sc.seam_label(STACK_Y, "THE KNOT", "my old code", "L0+0.4", color="RED", at="upper"),
          sc.seam_label(STACK_Y, "THE SPIRAL", "a little to the right", "L1+0.2", at="lower")]),
    ],
    end="Spiral or knot: which one would you ship?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    dict(say="sixteen agents cross one circle", quote=("labs/demo/README.md", "| Circle, Bottleneck | Sixteen agents "
                                                                             "cross a circle")),
    dict(say="the spiral comes from reciprocal avoidance's passing preference: a little to the right",
         quote=("external/Kinetra/docs/engine/navigation.md", "A small right-hand passing preference starts near "
                                                              "forward neighbors")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
