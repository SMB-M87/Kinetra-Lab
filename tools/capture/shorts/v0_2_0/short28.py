"""Short 28, "One lane, two directions": i4sim's Corridor passing.

One idea: a one-lane corridor is one zone, held by one mover at a time; the other waits in the
room outside, far enough back to leave the exit free, and enters once the first is fully out.
The picture is i4sim's own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "corridor-passing")]

HOOK = ("ONE LANE", "TRAFFIC FROM BOTH ENDS")
HEADER = sc.header("I4SIM · CORRIDOR PASSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=150,
    hook=["A corridor exactly one robot wide.", 0.3, "And traffic from both ends."],
    beats=[
        ("setup", ["Two movers want to get through, in opposite directions.", 0.3, "They'll have to take turns."],
         [sc.label("ONE ROBOT WIDE", "they must take turns", "L1")]),
        ("zone", ["The whole corridor is one zone, and one mover holds it.",
                  "The other waits in the room outside, far enough back to leave the exit free."],
         [sc.label("ONE ZONE", "held by one mover", "L0+0.6", "L1"),
          sc.label("EXIT KEPT FREE", "the other waits back", "L1+0.4", color="FIRE")]),
        ("clear", ["Only when the first is fully out does the next one go in.", 0.3, "Very British."],
         [sc.label("FULLY OUT", "then the next", "L0+0.6")]),
    ],
    end="And when a third robot shows up?")

CAPTIONS = {}

CLAIMS = [
    dict(say="opposing movers take turns through a one-lane corridor",
         quote=("labs/i4sim/blueprints/README.md", "Corridor traffic: opposing movers take turns through a one-lane "
                                                   "corridor")),
    dict(say="the corridor is one zone, held by one mover",
         quote=("docs/factory-simulation-architecture.md", "Corridor admission is exclusive for the entire run.")),
    dict(say="the other waits far enough back to leave the exit free",
         quote=("docs/factory-simulation-architecture.md", "enough into the entrance rooms to leave a full mover-length "
                                                           "exit pocket")),
    dict(say="once the first is fully out the next may enter",
         quote=("docs/factory-simulation-architecture.md", "After it fully clears the\ncorridor, the next request may "
                                                           "enter")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 780, "clip")
