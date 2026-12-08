"""Short 19, "Guess which one is my old code: the exit": Bottleneck twice, from the same step.

Under legacy steering, here the lower clip, the crowd piles up at the exit and the last agents
are still squeezing through when the group under reciprocal avoidance is already across.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "bottleneck", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("ONE EXIT, TWO CROWDS", "WHICH ONE IS MY OLD CODE?")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=230, reveal=2,
    hook=["Sixteen agents, one narrow exit.", 0.3, "Guess which crowd runs my old code."],
    beats=[
        ("setup", ["Same room, same exit, same start."], []),
        ("watch", ["One crowd funnels out, two by two.", 0.4, "The other one presses against the door."], []),
        ("reveal", ["Bottom: my old code. Forces push them apart, and they pile up at the door.",
                    "Top: the new code. Same door.", 0.3, "Less drama."],
         [sc.seam_label(STACK_Y, "PILE-UP", "my old code at the door", "L0+0.4", color="RED")]),
    ],
    end="Ever been in the bottom crowd, at a concert exit?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    dict(say="sixteen agents leave a room through one narrow exit",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Sixteen agents leave a room through one exit 2.4 units wide, "
                                                     "and come back.")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
