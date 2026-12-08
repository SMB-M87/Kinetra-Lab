"""Short 34, "Stuck forever, or one backs out": Corridor retreat twice, corridor traffic on and off.

Short 07 explains the retreat; this one shows what it saves. The movers start inside the
corridor, facing each other. With corridor traffic one backs out to its room; without it they
stand nose to nose for the whole clip.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("corridor-recovery")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["corridor-recovery"][1])

HOOK = ("TWO ROBOTS, NOSE TO NOSE", "ONE RULE GETS THEM OUT")

SCENES = sc.comparison(
    panels=sc.traffic_panels("CORRIDOR TRAFFIC"), hook_at=110,
    hook="Two robots stuck nose to nose. On top, one rule gets them out.",
    beats=[
        ("setup", ["They start inside a one-lane corridor, facing each other."], []),
        # The top pair parts about three seconds in, as this line begins.
        ("watch", ["On top, with corridor traffic on, one of them reverses to its room and lets the other through. "
                   "Below, with it off, nobody moves. For the rest of the clip."],
         [sc.seam_label(STACK_Y, "ONE BACKS OUT", "corridor retreat", "L0+0.3", color="ACCENT")]),
        ("rule", ["The rule: both stuck for six tenths of a second, then the shortest safe way out wins.",
                  sc.I4SIM_AIDS_LINE],
         [sc.seam_label(STACK_Y, "STUCK 0.6 SECONDS", "then the shortest safe way out", "L0+1.0", "L1", color="FIRE"),
          sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
    ],
    end="Should robots negotiate, or follow a rule like this?")

CAPTIONS = {"The rule: both stuck for six tenths of a second, then the shortest safe way out wins.":
            "The rule: both stuck for 0.6 seconds, then the shortest safe way out wins."}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    sc.I4SIM_OFF_BY_DEFAULT,
    dict(say="they start inside the corridor, facing each other; one backs out",
         quote=("labs/i4sim/blueprints/README.md", "Corridor retreat: movers meet head-on inside the corridor and one "
                                                   "backs out", "Its movers start inside the corridor")),
    dict(say="corridor recovery is part of corridor traffic",
         quote=("labs/i4sim/README.md", "Corridor recovery backs one of two movers already facing each other inside "
                                        "out to its entrance room.")),
    dict(say="both stuck for 0.6 s, then the shortest safe way out wins",
         quote=("docs/factory-simulation-architecture.md", "both have at least 0.6 s without route progress",
                "The shortest valid path wins")),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 760, "on")
