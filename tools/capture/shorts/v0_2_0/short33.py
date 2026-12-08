"""Short 33, "One lane, no rule": Corridor passing twice, corridor traffic on and off.

Without the rule both movers enter the corridor and meet nose to nose in the middle, where they
stay: neither can pass, and SAFETY STOP keeps them from touching.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("corridor-passing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["corridor-passing"][1])

HOOK = ("SAME CORRIDOR", "RULE SWITCHED OFF")

SCENES = sc.comparison(
    panels=sc.traffic_panels("CORRIDOR TRAFFIC"), hook_at=220,
    hook="Same corridor, same robots. Below, I switched off the one rule that keeps them moving.",
    beats=[
        ("setup", ["Top: corridor traffic on, so they take turns. Bottom: the same scene, with that rule off.",
                   sc.I4SIM_AIDS_LINE],
         [sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
        ("watch", ["Below, both drive in at once, and meet nose to nose in the middle. Neither can pass."],
         [sc.seam_label(STACK_Y, "NOSE TO NOSE", "in a one-lane corridor", "L0+1.6", color="RED")]),
        ("why", ["The safety stop keeps them from touching. So they wait, for good, while the top pair has long "
                 "since swapped ends."],
         [sc.seam_label(STACK_Y, "WAITING FOR GOOD", "no touch, no progress", "L0+1.0", color="FIRE")]),
    ],
    end="One rule, or one robot that knows to reverse?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_SAFETY, sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="without the rule, two movers entering a corridor together block each other",
         quote=("labs/i4sim/README.md", "Two movers entering a one-cell crossing or corridor together block each "
                                        "other.")),
    dict(say="the showcase turns corridor traffic on", quote=("labs/i4sim/blueprints/showcase/corridor-passing.json",
                                                              '"corridorTraffic": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 780, "on")
