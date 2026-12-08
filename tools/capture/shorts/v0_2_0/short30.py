"""Short 30, "Who waits at the crossing?": i4sim's Junction crossing.

One idea: a one-cell crossing is a gate: first come, first served, and only with a free exit on
the far side; the other mover waits at a stop line until the first has passed. The picture is
i4sim's own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "junction-crossing")]

HOOK = ("TWO ROBOTS, ONE CROSSING", "ONE HAS TO WAIT")
HEADER = sc.header("I4SIM · JUNCTION CROSSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=180,
    hook="Two robots, one crossing. One of them has to wait.",
    beats=[
        ("setup", ["This is i4sim, my factory simulation. Two movers head for the same crossing, one cell wide."],
         [sc.label("ONE-CELL CROSSING", "two movers", "L0+1.2")]),
        ("gate", ["The crossing is a gate: first come, first served, and only with a free exit on the other side."],
         [sc.label("FIRST COME", "first served", "L0+0.8", "L0+2.6"),
          sc.label("FREE EXIT", "or nobody enters", "L0+2.6", color="FIRE")]),
        ("wait", ["So one waits at its stop line until the other has passed. Then it goes."],
         [sc.label("STOP LINE", "wait until it has passed", "L0+0.6")]),
    ],
    end="First come, first served: fair, or too simple for a factory?")

CAPTIONS = {}

CLAIMS = [
    dict(say="one mover waits until the other has crossed",
         quote=("labs/i4sim/blueprints/README.md", "Junction traffic: one mover waits until the other has crossed")),
    dict(say="the crossing is a gate: first come, first served, and only with a free exit",
         quote=("labs/i4sim/README.md", "first come, first served, and only with a free exit pocket")),
    dict(say="the others wait at stop lines",
         quote=("docs/factory-simulation-architecture.md", "Non-admitted approaches get temporary stop lines enforced")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 340, "clip")
