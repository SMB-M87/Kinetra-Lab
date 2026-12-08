"""Short 23, "Guess which one is my old code: the swarm": Swarm twice, from the same step.

Thirty agents swarm around a lure on a figure eight with a pillar at its crossing. Under legacy
steering, here the lower clip, they seek points along their legs instead of tracking their
places, and the swarm strings out behind the lure.
"""
import showcases as sc

CAPTURES = sc.pair("demo", "swarm", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("THIRTY AGENTS, ONE LURE", "ONE SWARM IS MY OLD CODE")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=240, reveal=2,
    hook=["Thirty agents chase one lure.", 0.3, "One swarm runs my old code. Guess which."],
    beats=[
        ("setup", ["The lure runs a figure eight, with a pillar right where it crosses.", 0.3, "Mean, I know."], []),
        ("watch", ["One swarm stays a ball.", 0.5, "The other one grows a tail."], []),
        ("reveal", ["Bottom: my old code. It chases one point after another, and strings out like a comet.",
                    "Top: the new code. Each agent tracks its own place."],
         [sc.seam_label(STACK_Y, "COMET TAIL", "my old code lags behind", "L0+0.4", color="RED")]),
    ],
    end="Ball or comet: which one looks more alive to you?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [
    sc.LEGACY_SEEKS,
    dict(say="thirty agents swarm around one lure on a figure eight whose crossing holds a pillar",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Thirty agents swarm around one lure on a figure eight, whose "
                                                     "crossing holds a pillar.")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
