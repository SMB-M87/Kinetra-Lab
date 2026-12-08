"""Short 22, "Guess which one is my old code: the fleets": Fleet twice, from the same step.

Under legacy steering, here the upper clip, the agents seek points along their legs instead of
tracking their slots, and the arrows come apart where the fleets meet: over the measurement,
agents stood more than twice as far from their slots (0.76 units against 0.32).
"""
import showcases as sc

CAPTURES = sc.pair("demo", "fleet", sc.DEMO_CROP)
STACK_Y = sc.stack_y(sc.DEMO_HEIGHT)

HOOK = ("TWO FLEETS, HEAD-ON", "ONE OF THEM IS MY OLD CODE")

SCENES = sc.comparison(
    panels=sc.DEMO_PANELS, hook_at=300, reveal=2, old_on_top=True,
    hook=["Two fleets meet head-on. One of them falls apart.", 0.3, "Which one is my old code?"],
    beats=[
        ("setup", ["Same fleets, same lap, same start.", "Only the steering differs."], []),
        ("watch", ["Watch the arrows where they meet.", 1.0, "Still arrows?"], []),
        ("reveal", ["The top one is my old code. It chases one point after another,",
                    "so the arrows scatter, and straggle back.", "Below, every agent tracks its own slot."],
         [sc.seam_label(STACK_Y, "SCATTER", "my old code chases points", "L0+0.4", color="RED", at="upper")]),
        ("numbers", ["Over thirty seeds, my old code kept its agents more than twice as far from their places."],
         [sc.seam_label(STACK_Y, "0.76 vs 0.32", "units from the slot, old against new", "L0+1.0", color="FIRE")]),
    ],
    end="Tight formation, or loose flock: which do you want in a game?")

CAPTIONS = {}

CLAIMS = sc.LEGACY_CLAIMS + [sc.LEGACY_SEEKS, sc.SLOT_CLAIM]


def check(c, by_id) -> None:
    sc.same_length(c, "on", "off")
    sc.long_enough(c, 880, "on")
