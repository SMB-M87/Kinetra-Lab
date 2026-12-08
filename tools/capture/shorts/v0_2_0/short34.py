"""Short 34, "The steering it started with": H crossing twice, Improved above, Original below.

The same scene on i4sim's default steering profile and on the Original one, priority steering
alone as in the C# reference the factory came from. With it the four movers take far longer
to untangle in the middle bar.
"""
import showcases as sc

CAPTURES = sc.i4sim_pair("h-crossing")
STACK_Y = sc.stack_y(sc.I4SIM_CROPS["h-crossing"][1])

HOOK = ("SAME FOUR ROBOTS", "THE STEERING IT STARTED WITH")

SCENES = sc.comparison(
    panels=sc.panels("IMPROVED", "i4sim's default steering", "ORIGINAL", "as in the reference"),
    hook_at=170,
    hook=["Same four robots.", 0.3, "Below, the steering this factory started with."],
    beats=[
        ("setup", ["Top: Improved, my default.", "Bottom: Original. Priority steering alone, as in the reference "
                   "it came from."],
         [sc.aids_label(STACK_Y, "i4sim", "L1+0.4", "L1+4.0")]),
        ("watch", ["Watch the middle bar.", 0.5, "Top: they untangle, and arrive.", "Bottom: a four-robot knot."],
         [sc.seam_label(STACK_Y, "THE KNOT", "priority steering alone", "L2", color="RED")]),
        ("why", ["Improved keeps the old priority force,", "then adds seek and avoid, with exact rectangular clearance.",
                 0.3, "Robots aren't circles. Who knew."],
         [sc.seam_label(STACK_Y, "+ EXACT CLEARANCE", "rectangles, not circles", "L1+0.4", color="FIRE")]),
    ],
    end="Rewrite old code from scratch, or improve it step by step?")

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
