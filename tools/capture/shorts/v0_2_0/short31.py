"""Short 31, "The crossing without its gate": Junction crossing twice, junction traffic on and off.

Without the gate both movers enter the one-cell crossing together and block each other, and
they stay so: SAFETY STOP keeps them from touching, and nothing moves.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("junction-crossing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["junction-crossing"][1])

HOOK = ("SAME CROSSING", "GATE SWITCHED OFF")

SCENES = sc.comparison(
    panels=sc.traffic_panels("JUNCTION TRAFFIC"), hook_at=220,
    hook="Same crossing, same robots. Below, I switched off the gate.",
    beats=[
        ("setup", ["Top: junction traffic on, so one waits for the other. Bottom: the same scene, with that one "
                   "rule off.", sc.I4SIM_AIDS_LINE],
         [sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
        ("watch", ["Below, both drive in together, and block each other. And there they stay."],
         [sc.seam_label(STACK_Y, "DEADLOCK", "both inside, nobody leaves", "L0+1.4", color="RED")]),
        ("why", ["Nobody crashes: the safety stop holds them short of a touch. But nothing moves, either."],
         [sc.seam_label(STACK_Y, "SAFETY STOP", "no touch, no progress", "L0+0.8", color="FIRE")]),
    ],
    end="Gates on the floor, or smarter robots: which would you build?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_SAFETY, sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="without the gate, two movers entering a one-cell crossing together block each other",
         quote=("labs/i4sim/README.md", "Two movers entering a one-cell crossing or corridor together block each "
                                        "other.")),
    dict(say="the showcase turns junction traffic on", quote=("labs/i4sim/blueprints/showcase/junction-crossing.json",
                                                              '"junctionTraffic": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 1000, "on")
