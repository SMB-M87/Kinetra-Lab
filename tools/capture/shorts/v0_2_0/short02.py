"""Short 02, "Sixteen strangers": Demo's Circle, and how sixteen agents pass without a word.

One idea: nobody coordinates the crossing. Every agent avoids its neighbors by reciprocal
avoidance, taking half of each correction and counting on the other for the other half, and a
small preference to pass on the right turns the jam in the middle into a spiral. The picture is
Demo's own Circle showcase from kinetra_capture, with its route lines (where each agent heads).
"""

# Demo's Circle as kinetra_capture records it (960 x 540), cropped to the square of the circle.
CAPTURES = [("circle", "demo-circle-clip", "480:480:240:30")]

HOOK = ("SIXTEEN AGENTS, ONE CIRCLE", "NOBODY TALKS")

PANEL = dict(panel="circle", panel_y=430)
# Where the clip shows what a scene says: the spiral (from frame 90), the route lines (from 0).
LOOP_FRAME = SPIRAL = 90
HEADER = dict(k="header", text="DEMO · CIRCLE", sub="the lab's own debug view: lines are routes", a=-1, b=99)

SCENES = [
    dict(id="hook", **PANEL, start=SPIRAL, lead=0.25, tail=0.2, lines=[
        "Sixteen agents cross one circle. None of them talks to the others."],
        overlays=[dict(k="hook", a=-1.0, b="end+1"), dict(k="lower", a="end-0.1", b="end+3.2")]),
    dict(id="plan", **PANEL, start=0, lead=0.2, tail=0.3, lines=[
        "Each line is where one of them is headed: straight across, through the middle.",
        "Which is a problem, because so is everybody else."],
        overlays=[HEADER, dict(k="lower", a=-1, b=2.9),
                  dict(k="label", x=60, y=250, text="THE PLAN", sub="straight across, all sixteen", a="L0+0.6",
                       b="L1+1.4"),
                  dict(k="label", x=60, y=250, text="THE PROBLEM", sub="one middle, sixteen agents",
                       color="FIRE", a="L1+0.4", b=99)]),
    dict(id="rule", **PANEL, start="on", lead=0.3, tail=0.3, lines=[
        "So each one watches its neighbours, and takes half of every dodge. It trusts the other one to take "
        "the other half.",
        "No messages. No leader. Just good manners, in maths."],
        overlays=[HEADER, dict(k="label", x=60, y=250, text="HALF EACH", sub="every pair shares the dodge", a="L0+1.2",
                       b="L1"),
                  dict(k="label", x=60, y=250, text="NO MESSAGES", sub="each sees only its neighbours",
                       a="L1", b=99)]),
    dict(id="spiral", **PANEL, start=SPIRAL - 10, lead=0.3, tail=0.4, lines=[
        "And the spiral? One small rule: when in doubt, pass on the right."],
        overlays=[HEADER, dict(k="label", x=60, y=250, text="PASS ON THE RIGHT", sub="a small preference, nothing more",
                       color="FIRE", a="L0+1.4", b=99)]),
    dict(id="end", **PANEL, start="loop", lead=0.3, tail=1.4, lines=[
        "Sixteen polite strangers. How would you have solved it?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {}

CLAIMS = [
    dict(say="sixteen agents cross one circle",
         quote=("labs/demo/README.md", "| Circle, Bottleneck | Sixteen agents cross a circle")),
    dict(say="the lines are where each one is headed: Circle plans straight routes",
         quote=("labs/demo/README.md", "Crossing and Circle plan straight routes")),
    dict(say="Demo's agents avoid each other reciprocally, unless the legacy steering is asked for",
         quote=("labs/demo/README.md", "`\"avoidance\": \"legacy\"` for legacy steering instead of reciprocal "
                                       "avoidance")),
    dict(say="each takes half of every dodge, from what it sees of its neighbours",
         quote=("external/Kinetra/docs/engine/navigation.md", "Cooperative neighbors share pairwise corrections "
                                                              "equally",
                "`avoid_collisions(agent, preferred_velocity, neighbors, dt, settings)`")),
    dict(say="the spiral comes from a small preference to pass on the right",
         quote=("external/Kinetra/docs/engine/navigation.md", "A small right-hand passing preference starts near "
                                                              "forward neighbors before a symmetric crowd reaches a "
                                                              "packed standstill")),
]


def check(c, by_id) -> None:
    """Demo's own drawing: sixteen agents in the clip (its status line says AGENTS 16/16)."""
    assert len(c.footage("circle")) >= 280, "the Circle clip is shorter than one round"
