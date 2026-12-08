"""Short 26, "Who waits at the crossing?": i4sim's Junction crossing.

One idea: a one-cell crossing is a gate: first come, first served, and only with a free exit on
the far side; the other mover waits at a stop line until the first has passed. The picture is
i4sim's own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "junction-crossing")]

HOOK = ("TWO ROBOTS, ONE CROSSING", "SOMEBODY HAS TO WAIT")
HEADER = sc.header("I4SIM · JUNCTION CROSSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=180,
    hook=["Two robots, one crossing.", 0.3, "Somebody has to wait."],
    beats=[
        ("setup", ["This is i4sim, my factory simulation.", "Two movers head for the same crossing, one cell wide."],
         [sc.label("ONE-CELL CROSSING", "two movers", "L1+0.4")]),
        ("gate", ["The crossing is a gate. First come, first served,", "and only if the exit on the far side is free."],
         [sc.label("FIRST COME", "first served", "L0+0.8", "L1"),
          sc.label("FREE EXIT", "or nobody enters", "L1+0.2", color="FIRE")]),
        ("wait", ["So the other one waits at a stop line until the first has passed.", 0.3, "No honking."],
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
