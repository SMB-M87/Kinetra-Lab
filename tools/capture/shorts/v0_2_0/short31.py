"""Short 31, "Agreeing on sides": i4sim's Predictive passing.

One idea: two movers on a head-on course across an open floor are paired early and each given a
lane on its own side, checked against walls and every other mover; they move into their lanes,
pass, and go on to their goals. The picture is i4sim's own showcase clip from the gallery.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "predictive-passing")]

HOOK = ("COLLISION COURSE", "THEY AGREE ON SIDES")
HEADER = sc.header("I4SIM · PREDICTIVE PASSING", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=70,
    hook=["Two robots on a collision course.", 0.3, "They sort it out before they meet."],
    beats=[
        ("setup", ["They drive straight at each other, across an open floor."],
         [sc.label("HEAD-ON", "on an open floor", "L0+0.6")]),
        ("plan", ["Early on, they're paired up, and each gets a lane on its own side,",
                  "checked against the walls and everyone else."],
         [sc.label("A LANE EACH", "checked before they take it", "L0+1.0")]),
        ("pass", ["They move into their lanes, pass,", "and only then head on to their goals.", 0.3,
                  "Very civilised."],
         [sc.label("PASS, THEN GO ON", "back to the original goal", "L1", color="FIRE")]),
    ],
    end="Should robots just drive on the right, like we do?")

CAPTIONS = {}

CLAIMS = [
    dict(say="movers on a head-on course agree on sides",
         quote=("labs/i4sim/blueprints/README.md", "Predictive passing: movers on a head-on course agree on sides")),
    dict(say="paired early on checked side lanes",
         quote=("labs/i4sim/README.md", "pairs them early on checked side lanes")),
    dict(say="each lane is checked against the walls and every other mover",
         quote=("docs/factory-simulation-architecture.md", "Every formation/crossing sweep checks static grid clearance "
                                                           "with 2 mm footprint",
                "inflation, all other mover footprints in the snapshot")),
    dict(say="they move into their lanes, pass, then go on to their goals",
         quote=("docs/factory-simulation-architecture.md", "Pairs commit to two stages",
                "then both reach exit points beyond the encounter before replanning to their")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 400, "clip")
