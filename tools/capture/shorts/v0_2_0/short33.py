"""Short 33, "Four robots, no map": i4sim's H crossing.

One idea: four movers swap diagonal corners of the original H floor through its two-cell bar
without path planning: each steers straight at its goal, slides along the walls in its way and
avoids the others by steering alone. That works on an open floor only. The picture is i4sim's
own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "h-crossing")]

HOOK = ("FOUR ROBOTS SWAP CORNERS", "NONE OF THEM PLANS A ROUTE")
HEADER = sc.header("I4SIM · H CROSSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=60,
    hook=["Four robots swap corners.", 0.3, "Not one of them plans a route."],
    beats=[
        ("setup", ["This is the H from the original factory.",
                   "Four movers swap diagonal corners, through a bar two cells wide."],
         [sc.label("THE H", "from the original factory", "L0+0.4", "L1"),
          sc.label("DIAGONAL SWAP", "through a two-cell bar", "L1+0.2")]),
        ("steer", ["No path planning. Each one steers straight at its goal,",
                   "slides along any wall in its way, and dodges the others."],
         [sc.label("NO PATH PLANNING", "steering alone", "L0+0.4", color="FIRE")]),
        ("limit", ["Works great on an open floor.", 0.3, "Put it in a dead end, and it stays there."],
         [sc.label("OPEN FLOORS ONLY", "a pocket traps it", "L1", color="RED")]),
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
    dict(say="without planning, steering suits open floors only and cannot leave a dead end (a pocket)",
         quote=("labs/i4sim/README.md", "which suits open floors only: steering cannot leave a concave pocket")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 480, "clip")
