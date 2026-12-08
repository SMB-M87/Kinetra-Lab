"""Short 26, "A swarm on a figure eight": Demo's Swarm, thirty agents around one lure.

One idea: the agents' places around the lure are a sunflower spiral, which packs them evenly,
and the pillar at the crossing of the eight splits the swarm. The picture is Demo's own Swarm
clip from the gallery, in which the lure crosses its pillar.
"""
import showcases as sc

CAPTURES = [("clip", "demo-swarm-clip", sc.DEMO_CROP)]

HOOK = ("THIRTY AGENTS", "ONE MOVING POINT")
HEADER = sc.header("DEMO · SWARM", "the lab's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=200,
    hook="Thirty agents chase one moving point around a figure eight.",
    beats=[
        ("setup", ["One lure runs a figure eight. Thirty agents swarm around it, and right at the crossing stands "
                   "a pillar."],
         [sc.label("30 AGENTS", "one lure, one figure eight", "L0+0.6")]),
        # The swarm reaches the pillar again just after the setup.
        ("pillar", ["At the crossing, the swarm flows around the pillar, and closes behind it."],
         [sc.label("THE PILLAR", "at the crossing of the eight", "L0+0.3")]),
        ("sunflower", ["Their places around the lure are laid out like the seeds of a sunflower: a spiral that packs "
                       "them evenly."],
         [sc.label("SUNFLOWER", "a spiral of even places", "L0+1.4", color="FIRE")]),
    ],
    end="What should a swarm do when its leader runs into a wall?")

CAPTIONS = {}

CLAIMS = [
    dict(say="thirty agents swarm around one lure on a figure eight whose crossing holds a pillar",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Thirty agents swarm around one lure on a figure eight, whose "
                                                     "crossing holds a pillar.")),
    dict(say="a sunflower spiral packs their places evenly",
         quote=("labs/demo/src/world/scenarios.cpp", "// A sunflower spiral packs the slots evenly")),
    dict(say="the clip shows the lure cross its pillar",
         quote=("tools/capture/src/scenes/scenes.cpp", "Swarm's lure crosses its pillar")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 350, "clip")
