"""Short 28, "Forty agents, one meeting point": Demo's Rally, and the flow field it was made for.

One idea: forty agents heading for one place plan forty routes; in an experiment they share one
flow field instead, and routes planned fall by two thirds and touches almost to zero. The
picture is Rally as it runs today, with a route each (flow fields are off by default), from
kinetra_capture's shorts gallery, since the gallery has no Rally clip.
"""
import showcases as sc

CAPTURES = [("clip", "short-demo-rally-on-clip", sc.DEMO_CROP)]

HOOK = ("FORTY AGENTS, SIX PILLARS", "ONE MEETING POINT")
HEADER = sc.header("DEMO · RALLY", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=60,
    hook="Forty agents, six pillars, and they all want the same place.",
    beats=[
        ("setup", ["Forty agents cross between six pillars to a block of slots, and back home again."],
         [sc.label("40 AGENTS", "to one block of slots", "L0+0.6")]),
        ("routes", ["Right now, each plans its own route: forty routes to almost the same spot."],
         [sc.label("40 ROUTES", "one per agent", "L0+0.8", color="FIRE")]),
        ("fields", ["In an experiment, they share one flow field instead.",
                    "Routes planned per minute fell by two thirds, and touches almost to zero."],
         [sc.label("ONE FLOW FIELD", "shared by the crowd", "L0+0.4", "L1"),
          sc.label("−67 % ROUTES", "touches 8.53 → 0.03 a run", "L1+0.3")]),
    ],
    end="One map for the whole crowd, or a route each?")

CAPTIONS = {}

CLAIMS = [
    dict(say="forty agents cross between six pillars to a block of slots and back home",
         quote=("labs/demo/README.md", "| Rally | Forty agents cross between six pillars to a block of slots and back "
                                       "home")),
    dict(say="today each plans its own route: flow fields are off by default",
         quote=("labs/demo/README.md", "Off, the default until step 13, Demo plays as before, bit for bit.")),
    dict(say="with one flow field, routes planned per minute fell by two thirds and touches almost to zero",
         quote=("labs/demo/README.md", "| Routes planned per minute | 998 → 329, −67 %",
                "| Contact episodes | 8.53 → 0.03, −99.6 %")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 880, "clip")
