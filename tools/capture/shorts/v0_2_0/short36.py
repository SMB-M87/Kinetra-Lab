"""Short 36, "I deleted one rule: make way": Make way twice, the rule on and off.

Without make way the parked mover never moves, and the other stands behind it in the lane for
the whole clip, while a counter runs.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("make-way")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["make-way"][1])

HOOK = ("I DELETED ONE RULE", "THE PARKED ROBOT STAYS")

SCENES = sc.comparison(
    panels=sc.traffic_panels("MAKE WAY"), hook_at=140, keep=(1, sc.stuck_timer(STACK_Y, 40, "L0+0.2")),
    hook=["I deleted one rule.", 0.4, "Now the parked robot never moves. For anyone."],
    beats=[
        ("setup", ["Top: make way on. The parked one steps aside.", "Bottom: same lane, rule deleted."], []),
        ("watch", ["The bottom one waits behind it.", 0.6, "And waits.", 0.8, "Somebody, please, move."], []),
        ("why", ["A robot without a goal stays parked.", "Make way is the rule that says:", 0.2,
                 "parked is not the same as gone."],
         [sc.seam_label(STACK_Y, "PARKED ≠ GONE", "it can still move", "L2", color="FIRE")]),
    ],
    end="What else should a parked robot be allowed to do?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_SAFETY, sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="with make way, the parked one steps aside; it is this showcase's rule",
         quote=("labs/i4sim/blueprints/showcase/make-way.json", '"makeWay": true'),),
    dict(say="a robot without a goal stays parked",
         quote=("labs/i4sim/blueprints/README.md", "A mover without a goal stays parked")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 740, "on")
