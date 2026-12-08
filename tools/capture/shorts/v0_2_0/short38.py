"""Short 38, "The H, with the original steering": H crossing twice, Improved above, Original below.

The same scene on i4sim's default steering profile and on the Original one, priority steering
alone as in the C# reference the factory came from. With it the four movers take far longer
to untangle in the middle bar.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("h-crossing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["h-crossing"][1])

HOOK = ("SAME FOUR ROBOTS", "THE ORIGINAL STEERING")

SCENES = sc.comparison(
    panels=sc.panels("IMPROVED", "i4sim's default steering", "ORIGINAL", "as in the reference"),
    hook_at=170,
    hook="Same four robots, same swap. Below, the steering this factory started with.",
    beats=[
        ("setup", ["Top: Improved, i4sim's default. Bottom: Original, priority steering alone, as in the reference "
                   "it came from.", sc.I4SIM_AIDS_LINE],
         [sc.aids_label(STACK_Y, "i4sim", "L1", "L1+3.8")]),
        ("watch", ["Watch the middle bar. On top, they untangle and arrive. Below, the four knot up, and take far "
                   "longer to get out."],
         [sc.seam_label(STACK_Y, "THE KNOT", "priority steering alone", "L0+1.4", color="RED")]),
        ("why", ["Improved keeps the priority force, then adds seek and avoid, with exact rectangular clearance."],
         [sc.seam_label(STACK_Y, "+ EXACT CLEARANCE", "rectangles, not circles", "L0+1.6", color="FIRE")]),
    ],
    end="Rewrite the old code, or improve it step by step?")

CAPTIONS = {}

CLAIMS = [
    sc.I4SIM_AIDS_CLAIM,
    dict(say="Improved is the default: priority steering's collision force, then seek-and-avoid with exact "
             "rectangular clearance",
         quote=("labs/i4sim/README.md", "| Improved (default) | Priority steering's collision force, then "
                                        "seek-and-avoid with exact rectangular clearance |")),
    dict(say="Original is priority steering alone, as in the reference",
         quote=("labs/i4sim/README.md", "| Original | Priority steering alone, as in the reference |")),
    dict(say="the scene ships on Improved", quote=("labs/i4sim/blueprints/showcase/h-crossing.json",
                                                   '"profile": "improved"')),
]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 960, "on")
