"""Short 37, "Four robots, no map": i4sim's H crossing.

One idea: four movers swap diagonal corners of the original H floor through its two-cell bar
without path planning: each steers straight at its goal, slides along the walls in its way and
avoids the others by steering alone. That works on an open floor only. The picture is i4sim's
own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "h-crossing")]

HOOK = ("FOUR ROBOTS SWAP CORNERS", "NONE OF THEM HAS A MAP")
HEADER = sc.header("I4SIM · H CROSSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=60,
    hook="Four robots swap corners, and not one of them plans a route.",
    beats=[
        ("setup", ["This is the H of the original factory. Four movers swap diagonal corners, through a bar two "
                   "cells wide."],
         [sc.label("THE H", "from the original factory", "L0+0.6", "L0+3.0"),
          sc.label("DIAGONAL SWAP", "through a two-cell bar", "L0+3.0")]),
        ("steer", ["No path planning. Each one steers straight at its goal, slides along the walls in its way, and "
                   "avoids the others."],
         [sc.label("NO PATH PLANNING", "steering alone", "L0+0.4", color="FIRE")]),
        ("limit", ["It only works on an open floor like this. In a dead-end pocket, steering alone can't get out."],
         [sc.label("OPEN FLOORS ONLY", "a pocket traps it", "L0+1.0", color="RED")]),
    ],
    end="Do robots need maps, or just good reflexes?")

CAPTIONS = {}

CLAIMS = [
    dict(say="the four corner movers of the original H swap diagonal corners through its two-cell bar without "
             "path planning; each steers straight at its goal, slides along walls and avoids the others",
         quote=("labs/i4sim/blueprints/README.md", "the four corner movers of the original `H` layout swap diagonal "
                                                   "corners through its two-cell middle bar without path planning; "
                                                   "each steers straight at its goal, slides along the walls in its "
                                                   "way and avoids the others by steering alone")),
    dict(say="without planning, steering suits open floors only and cannot leave a pocket",
         quote=("labs/i4sim/README.md", "which suits open floors only: steering cannot leave a concave pocket")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 480, "clip")
