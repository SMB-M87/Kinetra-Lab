"""Short 40, "Without make way": Make way twice, the rule on and off.

Without make way the parked mover never moves, and the other stands behind it in the lane for
the whole clip.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("make-way")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["make-way"][1])

HOOK = ("SAME LANE", "MAKE WAY SWITCHED OFF")

SCENES = sc.comparison(
    panels=sc.traffic_panels("MAKE WAY"), hook_at=140,
    hook="Same lane, same parked robot. Below, it doesn't know to make way.",
    beats=[
        ("setup", ["Top: make way on, so the parked one steps aside. Bottom: the same scene, with that rule off.",
                   sc.I4SIM_AIDS_LINE],
         [sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
        ("watch", ["Below, the parked mover never moves. The other one waits behind it, in the lane, for good."],
         [sc.seam_label(STACK_Y, "STUCK FOR GOOD", "the parked one never moves", "L0+1.2", color="RED")]),
        ("why", ["Parked means: off the road. Make way is what turns that back into: on the road, for a moment."],
         [sc.seam_label(STACK_Y, "PARKED ≠ GONE", "it can still move", "L0+1.4", color="FIRE")]),
    ],
    end="What else should a parked robot be allowed to do?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_SAFETY, sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="with make way, the parked one yields into the side bay; it is this showcase's rule",
         quote=("labs/i4sim/blueprints/showcase/make-way.json", '"makeWay": true'),),
    dict(say="a mover without a goal stays parked",
         quote=("labs/i4sim/blueprints/README.md", "A mover without a goal stays parked")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 740, "on")
