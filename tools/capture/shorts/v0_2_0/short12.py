"""Short 12, "One click": the player crosses Demo's Maze along the route of one click.

One idea: a click plans a whole route. The gallery's Maze clip clicks a cell at the far side
once, and the player, the green box, walks its route (the green line) through the maze and past
the six agents until it stands at its goal, after 32 seconds.
"""
import showcases as sc

CAPTURES = [("clip", "demo-maze-clip", sc.DEMO_CROP)]

HOOK = ("ONE CLICK", "ONE ROUTE THROUGH THE MAZE")
HEADER = sc.header("DEMO · MAZE", "the player's route is the green line")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=420,
    hook="One click, and the green box finds its way through the whole maze.",
    beats=[
        ("click", ["The green box is the player. I clicked once, on a cell at the far side.",
                   "The green line is the route it planned, through every turn."],
         [sc.label("ONE CLICK", "on a far cell", "L0+0.6", "L1"),
          sc.label("THE GREEN LINE", "the route it planned", "L1+0.3", color="ACCENT")]),
        ("crowd", ["On the way it meets the six agents that shuttle through the same maze, and slips past them."],
         [sc.label("SIX AGENTS", "on their own routes", "L0+0.6")]),
        ("goal", ["Thirty-two seconds after the click, it stands on the cell I chose."],
         [sc.label("32 SECONDS", "from click to goal", "L0+0.5", color="FIRE")]),
    ],
    end="What would you send it to find next?")

CAPTIONS = {"Thirty-two seconds after the click, it stands on the cell I chose.":
            "32 seconds after the click, it stands on the cell I chose."}

CLAIMS = [
    dict(say="click a far cell to send the player",
         quote=("labs/demo/README.md", "| Maze | Six agents shuttle across a labyrinth; click a far cell to send the "
                                       "player")),
    dict(say="the clip clicks once and the player walks its route to its goal in 32 seconds",
         quote=("tools/capture/src/scenes/scenes.cpp",
                "Maze until the player has walked the route and stands at its goal (32 s)",
                "The Maze clip ended before the player reached its goal")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 900, "clip")
    # The clip is 32 seconds; the short must not loop back to before the click under its last line.
    last = by_id["end"]
    assert last["start"] + last["frames"] <= len(c.footage("clip")), "the short outlasts the player's walk"
