"""Short 30, "Who backs out?": Corridor retreat twice, corridor traffic on and off.

Short 07 explains the retreat; this one shows what it saves. The movers start inside the
corridor, facing each other. With corridor traffic one backs out to its room; without it they
stand nose to nose for the whole clip, and a counter runs.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("corridor-recovery")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["corridor-recovery"][1])

HOOK = ("NOSE TO NOSE", "WHO BACKS OUT?")

SCENES = sc.comparison(
    panels=sc.traffic_panels("CORRIDOR TRAFFIC"), hook_at=110, keep=(1, sc.stuck_timer(STACK_Y, 10, "L1")),
    hook=["Two robots, nose to nose, in a corridor one robot wide.", 0.3, "Who backs out?"],
    beats=[
        ("setup", ["Top: the rule is on. Bottom: I deleted it."], []),
        # The top pair parts about three seconds in, as this beat begins.
        ("watch", ["Top: one of them reverses to its room, and lets the other through.", "Bottom:", 0.8,
                   "nothing. For the rest of the clip."],
         [sc.seam_label(STACK_Y, "ONE BACKS OUT", "corridor retreat", "L0+0.3", at="upper")]),
        ("rule", ["The rule: both stuck for six tenths of a second,", "then the shortest safe way out wins.", 0.3,
                  "The bottom pair is well past that."],
         [sc.seam_label(STACK_Y, "STUCK 0.6 SECONDS", "then the shortest safe way out", "L0+0.6", color="FIRE")]),
    ],
    end="Should robots negotiate, or just follow a rule like this?")

CAPTIONS = {"The rule: both stuck for six tenths of a second,": "The rule: both stuck for 0.6 seconds,"}

CLAIMS = [
    sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="they start inside the corridor, facing each other; one backs out",
         quote=("labs/i4sim/blueprints/README.md", "Corridor retreat: movers meet head-on inside the corridor and one "
                                                   "backs out", "Its movers start inside the corridor")),
    dict(say="corridor recovery, part of corridor traffic, backs one out to its room",
         quote=("labs/i4sim/README.md", "Corridor recovery backs one of two movers already facing each other inside "
                                        "out to its entrance room.")),
    dict(say="both stuck for 0.6 s, then the shortest safe way out wins",
         quote=("docs/factory-simulation-architecture.md", "both have at least 0.6 s without route progress",
                "The shortest valid path wins")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 760, "on")
