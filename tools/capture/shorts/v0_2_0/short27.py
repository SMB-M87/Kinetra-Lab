"""Short 27, "I deleted one rule: the crossing": Junction crossing twice, junction traffic on and off.

The first of the series *I deleted one rule*: the showcase as it ships above, the same robots
from the same start below with one traffic rule switched off. Without the gate both movers
enter the one-cell crossing together and block each other, and they stay so: SAFETY STOP keeps
them from touching, and nothing moves. A counter runs from the moment they stand stuck; the
AIDS layer's pink frames show each one watching the other.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("junction-crossing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["junction-crossing"][1])

HOOK = ("I DELETED ONE RULE", "WATCH THE BOTTOM")

SCENES = sc.comparison(
    panels=sc.traffic_panels("JUNCTION TRAFFIC"), hook_at=220, keep=(1, sc.stuck_timer(STACK_Y, 45, "L0+0.2")),
    hook=["I deleted one rule from my factory.", 0.4, "Just one."],
    beats=[
        ("setup", ["Top: the crossing as it ships. One robot waits, the other goes.",
                   "Bottom: same robots, same start. No junction traffic."], []),
        ("watch", ["They both drive in.", 0.8, "And, well. That's it. That's the video."], []),
        ("aids", ["The pink frames show whom each robot is watching.", 0.5, "Each other."],
         [sc.aids_label(STACK_Y, "i4sim", "L0+0.3")]),
        ("safety", ["Nobody crashes. The safety stop sees to that.", 0.3, "Nobody moves, either."],
         [sc.seam_label(STACK_Y, "SAFETY STOP", "no touch, no progress", "L0+0.6", color="FIRE")]),
    ],
    end="Which rule should I delete next?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_SAFETY, sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="without the gate, two movers entering a one-cell crossing together block each other",
         quote=("labs/i4sim/README.md", "Two movers entering a one-cell crossing or corridor together block each "
                                        "other.")),
    dict(say="the crossing as it ships has junction traffic on",
         quote=("labs/i4sim/blueprints/showcase/junction-crossing.json", '"junctionTraffic": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 1000, "on")
