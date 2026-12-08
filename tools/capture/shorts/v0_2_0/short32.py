"""Short 32, "I deleted one rule: the pass": Predictive passing twice, on and off.

Without predictive passing the two movers drive nose to nose and brake in front of each other
before steering squeezes them past; with it, they take their side lanes early. Nobody stands
stuck here, so this one has no counter.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("predictive-passing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["predictive-passing"][1])

HOOK = ("I DELETED ONE RULE", "PLAN THE PASS, OR BRAKE?")

SCENES = sc.comparison(
    panels=sc.traffic_panels("PREDICTIVE PASS"), hook_at=70,
    hook=["Same robots, same collision course.", 0.3, "I deleted one rule from the bottom pair."],
    beats=[
        ("setup", ["Top: predictive passing. They pick their sides early.", "Bottom: no plan. Just reflexes.",
                   "The pink frames show whom each robot is watching."],
         [sc.aids_label(STACK_Y, "i4sim", "L2", "L2+3.6")]),
        ("watch", ["Bottom: nose to nose.", 0.4, "Brake.", 0.4, "Squeeze past.",
                   "Top: they just pass, on lanes they checked first."],
         [sc.seam_label(STACK_Y, "NOSE TO NOSE", "then a squeeze", "L0", "L3", color="RED"),
          sc.seam_label(STACK_Y, "SIDES PICKED EARLY", "lanes checked first", "L3+0.2", at="upper")]),
        ("why", ["On an open floor, both get through.", "In a busy factory, that brake is where the jams begin."],
         [sc.seam_label(STACK_Y, "THE BRAKE", "where jams begin", "L1+0.4", color="FIRE")]),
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
    dict(say="the showcase as it ships has predictive passing on",
         quote=("labs/i4sim/blueprints/showcase/predictive-passing.json", '"predictivePassing": true')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 800, "on")
