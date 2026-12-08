"""Short 29, "I deleted one rule: the corridor": Corridor passing twice, corridor traffic on and off.

Without the rule both movers enter the corridor and meet nose to nose in the middle, where they
stay: neither can pass, neither backs out (corridor recovery is part of the rule), and SAFETY
STOP keeps them from touching. A counter runs from the moment they stand stuck.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("corridor-passing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["corridor-passing"][1])

HOOK = ("I DELETED ONE RULE", "ONE LANE, TWO ROBOTS")

SCENES = sc.comparison(
    panels=sc.traffic_panels("CORRIDOR TRAFFIC"), hook_at=220, keep=(1, sc.stuck_timer(STACK_Y, 60, "L1")),
    hook=["One lane. Two robots.", 0.3, "I deleted the rule that says who goes first."],
    beats=[
        ("setup", ["Top: corridor traffic on, so they take turns.", "Bottom: rule deleted. Same robots, same start."],
         []),
        ("watch", ["Bottom: they both drive in at once,", "and meet nose to nose in the middle.", 0.6,
                   "Neither backs out. Why would it? Nobody told it to."], []),
        ("aids", ["The pink frames show whom each robot is watching.", 0.3,
                  "Up top, they've long since swapped ends."],
         [sc.aids_label(STACK_Y, "i4sim", "L0+0.3")]),
    ],
    end="So who should back up?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="without the rule, two movers entering a corridor together block each other",
         quote=("labs/i4sim/README.md", "Two movers entering a one-cell crossing or corridor together block each "
                                        "other.")),
    dict(say="neither backs out: backing out (corridor recovery) is part of corridor traffic",
         quote=("labs/i4sim/README.md", "Corridor recovery backs one of two movers already facing each other inside "
                                        "out to its entrance room.")),
    dict(say="the showcase as it ships has corridor traffic on",
         quote=("labs/i4sim/blueprints/showcase/corridor-passing.json", '"corridorTraffic": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 780, "on")
