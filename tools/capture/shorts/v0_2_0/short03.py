"""Short 03, "What an enemy thinks": Dotio's enemies with their AI states drawn over them.

One idea: a game enemy's mind here is a small state machine, and the debug view writes its
state above every enemy. The picture is Dotio's own debug clip from kinetra_capture, every layer
on, cropped to the part of the maze where the enemies meet the player.
"""

CAPTURES = [("maze", "dotio-debug-clip", "480:398:60:0")]

HOOK = ("THIS IS WHAT A", "GAME ENEMY THINKS")

PANEL = dict(panel="maze", panel_y=470)
HEADER = dict(k="header", text="DOTIO · DEBUG VIEW", sub="the word above an enemy is its state", a=-1, b=99)
LOOP_FRAME = 40

SCENES = [
    dict(id="hook", **PANEL, start=LOOP_FRAME, lead=0.25, tail=0.2, lines=[
        "This is what a game enemy is thinking."],
        overlays=[dict(k="hook", a=-1.0, b="end+1"), dict(k="lower", a="end-0.1", b="end+3.2")]),
    dict(id="states", **PANEL, start="on", lead=0.2, tail=0.3, lines=[
        "The word above each one is its state. There are five: wander, attack, pursue, recover, and kamikaze."],
        overlays=[HEADER, dict(k="lower", a=-1, b=2.9),
                  dict(k="label", x=60, y=250, text="FIVE STATES", sub="one at a time, per enemy", a="L0+1.6",
                       b=99)]),
    dict(id="chase", **PANEL, start="on", lead=0.3, tail=0.3, lines=[
        "It wanders until it sees you. Then it attacks, from a distance.",
        "Lose it, and it pursues you along a route through the maze."],
        overlays=[HEADER,
                  dict(k="label", x=60, y=250, text="WANDER → ATTACK", sub="on sight of the player", a="L0+0.4",
                       b="L1"),
                  dict(k="label", x=60, y=250, text="ATTACK → PURSUE", sub="when it loses sight", color="FIRE",
                       a="L1", b=99)]),
    dict(id="recover", **PANEL, start="on", lead=0.3, tail=0.3, lines=[
        "Out of arrows, it runs somewhere you can't see it, and reloads.",
        "And with one hit left, a fuzzy rule may decide it's kamikaze time."],
        overlays=[HEADER,
                  dict(k="label", x=60, y=250, text="RECOVER", sub="hide, reload two arrows per cooldown",
                       a="L0+0.6", b="L1"),
                  dict(k="label", x=60, y=250, text="KAMIKAZE", sub="only at exactly one hit left", color="RED",
                       a="L1+0.4", b=99)]),
    dict(id="end", **PANEL, start="loop", lead=0.3, tail=1.4, lines=[
        "Simple rules, and they still surprise me. Which state would you add?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {}

CLAIMS = [
    dict(say="five states: wander, attack, pursue, recover and kamikaze",
         quote=("labs/dotio/README.md", "An enemy holds one of five state types, `Wander`, `Attack`, `Pursue`, "
                                        "`Recover` and `Kamikaze`")),
    dict(say="the word above each enemy is its state; the clip has every debug layer on",
         quote=("labs/dotio/README.md", "ACTIVE AGENTS, AI STATES"),
         ),
    dict(say="it wanders until it sees you, then attacks from a distance",
         quote=("labs/dotio/README.md", "| Attack, on sight of the player |",
                "| Attack | Keeps fear × ammunition used (plus half a cell) from the player")),
    dict(say="losing sight, it pursues along a route",
         quote=("labs/dotio/README.md", "Pursue on lost sight", "| Pursue | Follows a route to the player")),
    dict(say="out of arrows it hides and reloads",
         quote=("labs/dotio/README.md", "Recover when out of ammunition",
                "| Recover | Runs to a shelter and reloads two arrows per cooldown while unseen")),
    dict(say="kamikaze by a fuzzy rule at one hit left",
         quote=("labs/dotio/README.md", "Kamikaze by the fuzzy rule at one hit left",
                "kamikaze is reachable only at exactly one hit left")),
    dict(say="the clip is Dotio's debug clip with every layer on",
         quote=("docs/media/README.md", "Dotio's AI from a wide view, twelve seconds with every debug layer on")),
]


def check(c, by_id) -> None:
    assert len(c.footage("maze")) >= 300, "the Dotio clip is shorter than expected"
