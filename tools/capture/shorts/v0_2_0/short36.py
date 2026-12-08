"""Short 36, "Plan the pass, or brake": Predictive passing twice, on and off.

Without predictive passing the two movers drive nose to nose and brake in front of each other
before reciprocal avoidance squeezes them past; with it, they take their side lanes early.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("predictive-passing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["predictive-passing"][1])

HOOK = ("SAME ROBOTS, SAME COURSE", "PLAN THE PASS, OR BRAKE?")

SCENES = sc.comparison(
    panels=sc.traffic_panels("PREDICTIVE PASS"), hook_at=70,
    hook="Same robots, same collision course. Only the top pair plans its pass.",
    beats=[
        ("setup", ["Top: predictive passing on. Bottom: off. Same start, same floor.", sc.I4SIM_AIDS_LINE],
         [sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
        ("watch", ["Below, they drive nose to nose and brake in front of each other, then squeeze past. On top, "
                   "they pick their sides early, on lanes checked to be clear."],
         [sc.seam_label(STACK_Y, "NOSE TO NOSE", "then a squeeze", "L0+1.4", "L0+4.6", color="RED"),
          sc.seam_label(STACK_Y, "SIDES PICKED EARLY", "lanes checked first", "L0+4.6")]),
        ("why", ["On an open floor both get through. In a busy factory, that brake is where the jams begin."],
         [sc.seam_label(STACK_Y, "THE BRAKE", "where jams begin", "L0+2.0", color="FIRE")]),
    ],
    end="Plan ahead, or trust your reflexes?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="without it, two head-on movers on an open floor brake in front of each other",
         quote=("labs/i4sim/README.md", "Two head-on movers on an open floor brake in front of each other")),
    dict(say="with it they are paired early on checked side lanes",
         quote=("labs/i4sim/README.md", "pairs them early on checked side lanes")),
    dict(say="the showcase turns predictive passing on",
         quote=("labs/i4sim/blueprints/showcase/predictive-passing.json", '"predictivePassing": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 800, "on")
