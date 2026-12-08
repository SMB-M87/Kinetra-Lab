"""Short 18, "Sixteen agents, one exit": Demo's Bottleneck, a room left through one narrow exit.

One idea: an exit 2.4 units wide for agents 0.9 units across lets at most two through side by
side, so the crowd funnels. The picture is Demo's own Bottleneck clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-bottleneck-clip", sc.DEMO_CROP)]

HOOK = ("SIXTEEN AGENTS", "ONE NARROW EXIT")
HEADER = sc.header("DEMO · BOTTLENECK", "the lab's own debug view: lines are routes")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=60,
    hook=["Sixteen agents. One room.", 0.3, "One very narrow way out."],
    beats=[
        ("setup", ["The exit is two point four units wide. Each agent is nine tenths of a unit across.",
                   "So two fit side by side.", 0.3, "Three don't. I checked."],
         [sc.label("2.4 UNITS", "the exit", "L0+0.6", "L1"),
          sc.label("0.9 UNITS", "each agent", "L0+2.4", "L1"),
          sc.label("TWO ABREAST", "never three", "L1+0.3", color="FIRE")]),
        # The clip's crowd stands on the far side after the setup and funnels back after that.
        ("back", ["On the far side, they find their places.", "Then, of course, all sixteen come back."],
         [sc.label("AND BACK", "the showcase repeats", "L1+0.2")]),
        ("funnel", ["Watch them funnel into the gap.", "Nobody is in charge of the queue.", 0.4, "There is no queue."],
         [sc.label("NO QUEUE", "nobody in charge", "L1+0.2")]),
    ],
    end="Wider door, or fewer agents: what would you change?")

CAPTIONS = {"The exit is two point four units wide. Each agent is nine tenths of a unit across.":
            "The exit is 2.4 units wide. Each agent is 0.9 units across."}

CLAIMS = [
    dict(say="sixteen agents leave a room through one exit 2.4 units wide, and come back",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Sixteen agents leave a room through one exit 2.4 units wide, "
                                                     "and come back.")),
    dict(say="each agent is 0.9 units across: Bottleneck's radius is 0.45",
         quote=("labs/demo/src/world/scenarios.cpp", "Layout bottleneck() {\n    Layout layout;\n    "
                                                     "layout.radius = 0.45f;")),
]
assert 2 * 0.9 <= 2.4 < 3 * 0.9  # two abreast fit, three do not


def check(c, by_id) -> None:
    sc.long_enough(c, 400, "clip")
