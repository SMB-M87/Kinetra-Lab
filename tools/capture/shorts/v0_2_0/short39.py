"""Short 39, "Make way": i4sim's Make way showcase.

One idea: a parked mover that blocks a lane steps aside. The stall detector notices the mover
that cannot get through, the parked one yields into the side bay below the lane and parks again
afterwards, on the way out and on the way back. The picture is i4sim's own showcase clip.
"""
import showcases as sc

CAPTURES = [sc.i4sim_capture("clip", "make-way")]

HOOK = ("A PARKED ROBOT BLOCKS THE LANE", "WATCH IT STEP ASIDE")
HEADER = sc.header("I4SIM · MAKE WAY", "the factory simulation's own debug view")

SCENES = sc.explainer(
    panel_y=560, header=HEADER, hook_at=70,
    hook="A parked robot is in the way. Watch it step aside.",
    beats=[
        ("setup", ["One mover is parked in a lane one cell wide. Another one needs to get through."],
         [sc.label("PARKED IN THE LANE", "one cell wide", "L0+0.6")]),
        ("stall", ["The stall detector notices the stuck mover. So the parked one drives into the side bay below, "
                   "and clears the lane."],
         [sc.label("STALL DETECTED", "someone can't get through", "L0+0.6", "L0+3.0", color="FIRE"),
          sc.label("INTO THE BAY", "the lane is clear", "L0+3.0")]),
        ("back", ["When the other has passed, it returns and parks again. On the way back, the same."],
         [sc.label("AND BACK", "it parks again", "L0+1.0")]),
    ],
    end="Should a parked robot move for anyone, or only for urgent loads?")

CAPTIONS = {}

CLAIMS = [
    dict(say="a mover drives through a one-cell lane where another is parked; the stall detector notices, the parked "
             "one yields into the side bay below and parks again, on the way out and back",
         quote=("labs/i4sim/blueprints/README.md", "Make way: a mover drives through a one-cell lane in which another "
                                                   "mover is parked; the stall detector notices the stalled mover and "
                                                   "the parked one yields into the side bay below the lane, then parks "
                                                   "again, on the way out and on the way back")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 370, "clip")
