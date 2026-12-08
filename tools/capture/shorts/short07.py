"""Short 07, "Who backs out": two movers of i4sim meet head-on in a one-lane corridor.

One idea: a fixed traffic rule, not a negotiation, decides which mover reverses: both must be
stuck, at most four escapes are checked, the shortest safe one wins and an ID breaks a tie. The
picture is i4sim's own Corridor retreat showcase from kinetra_capture, with its status line
(RETREAT, CONTACTS).
"""

CAPTURES = [("corridor", "i4sim-showcase-corridor-recovery-clip", "600:330:180:125")]

HOOK = ("TWO ROBOTS, ONE CORRIDOR", "WHO BACKS OUT?")

PANEL = dict(panel="corridor", panel_y=560)
HEADER = dict(k="header", text="I4SIM · CORRIDOR RETREAT", sub="the factory simulation's own debug view", a=-1,
              b=99)
LOOP_FRAME = 75

SCENES = [
    dict(id="hook", **PANEL, start=LOOP_FRAME, lead=0.25, tail=0.2, lines=[
        "Two robots meet in a corridor. Who backs out?"],
        overlays=[dict(k="hook", a=-1.0, b="end+1"), dict(k="lower", a="end-0.1", b="end+3.2")]),
    dict(id="stuck", **PANEL, start=0, lead=0.2, tail=0.3, lines=[
        "This is i4sim, my factory simulation. The corridor is one robot wide.",
        "First, nothing happens. Both must stand still for six tenths of a second."],
        overlays=[HEADER, dict(k="lower", a=-1, b=2.9),
                  dict(k="label", x=60, y=250, text="STUCK FOR 0.6 S", sub="both, before anything happens",
                       a="L1+0.6", b=99)]),
    dict(id="rule", **PANEL, start="on", lead=0.3, tail=0.3, lines=[
        "Then it checks at most four escapes: either robot, reversing to either end. The shortest safe one wins.",
        "A tie? Their ID numbers break it. Very corporate."],
        overlays=[HEADER,
                  dict(k="label", x=60, y=250, text="4 ESCAPES CHECKED", sub="shortest safe path wins", a="L0+1.0",
                       b="L1"),
                  dict(k="label", x=60, y=250, text="TIE → ID NUMBER", sub="no negotiation", color="FIRE",
                       a="L1+0.3", b=99)]),
    dict(id="limit", **PANEL, start="on", lead=0.3, tail=0.3, lines=[
        "Fair warning: three robots in one corridor, and this rule gives up."],
        overlays=[HEADER, dict(k="label", x=60, y=250, text="LIMIT: TWO ROBOTS", sub="three or more: not handled",
                               color="RED", a="L0+1.0", b=99)]),
    dict(id="end", **PANEL, start="loop", lead=0.3, tail=1.4, lines=[
        "So who should have priority: the shortest way out, or the most important load?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {"First, nothing happens. Both must stand still for six tenths of a second.":
            "First, nothing happens. Both must stand still for 0.6 seconds."}

CLAIMS = [
    dict(say="the corridor is one robot wide; one of two facing movers backs out",
         quote=("labs/i4sim/README.md", "Two movers entering a one-cell crossing or corridor together block each "
                                        "other.")),
    dict(say="corridor recovery backs one of two facing movers out",
         quote=("labs/i4sim/README.md", "Corridor recovery backs one of two movers already facing each other inside "
                                        "out to its entrance room.")),
    dict(say="both must stand still for 0.6 s first",
         quote=("docs/factory-simulation-architecture.md", "recovery may start after\nboth have at least 0.6 s "
                                                           "without route progress")),
    dict(say="at most four escapes, the shortest safe one wins, an ID breaks a tie",
         quote=("docs/factory-simulation-architecture.md", "At most four candidates are checked: either mover "
                                                           "reversing to either side of its\nentrance room.",
                "The shortest valid path wins; equal costs prefer the higher stable ID.")),
    dict(say="three robots in one corridor are not handled",
         quote=("docs/factory-simulation-architecture.md", "handle three or more opposing\noccupants")),
]


def check(c, by_id) -> None:
    assert len(c.footage("corridor")) >= 300, "the corridor clip is shorter than expected"
