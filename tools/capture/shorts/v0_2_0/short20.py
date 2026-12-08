"""Short 20, "How often do they bump?": Chaos, and the touches counted over thirty seeds.

One idea: a measurement. The standard experiment runs every showcase for 60 seconds on 30 seeds
and counts every contact episode between two agents: Chaos has 1.43 a run. A tuning search for
the avoidance values cut Chaos's worst held-out seed from 5 to 2; the guarantee in the works
aims at zero. The picture is the Chaos clip from the gallery.
"""
import showcases as sc

CAPTURES = [("clip", "demo-chaos-clip", sc.DEMO_CROP)]

HOOK = ("FORTY STRANGERS", "HOW OFTEN DO THEY BUMP?")
HEADER = sc.header("DEMO · CHAOS", "counted by the lab's experiment harness")

SCENES = sc.explainer(
    panel_y=440, header=HEADER, hook_at=180,
    hook=["Forty strangers cross one room.", 0.3, "How often do they bump into each other?"],
    beats=[
        ("measure", ["I ran it for a minute, on thirty different seeds,", "and counted every touch between two agents."],
         [sc.label("30 SEEDS × 60 SECONDS", "every touch counted", "L0+0.8")]),
        ("result", ["About one and a half a minute.", 0.4, "Forty agents, all crossing,", "and almost always: nothing."],
         [sc.label("1.43 A MINUTE", "touches between two agents", "L0+0.4", color="FIRE")]),
        ("tuning", ["Then I let a search tune the steering.", "The worst seed went from five touches to two.",
                    0.3, "The goal is zero. I'm working on it."],
         [sc.label("WORST SEED 5 → 2", "after tuning", "L1+0.2", "L2"),
          sc.label("GOAL: ZERO", "in every run", "L2+0.2")]),
    ],
    end="One bump a minute: fine, or not fine?")

CAPTIONS = {}

CLAIMS = [
    dict(say="forty agents cross one room, each on its own",
         quote=("labs/demo/src/world/scenarios.cpp", "/// Forty agents travel to random points between five pillars, "
                                                     "each on its own.")),
    dict(say="every showcase, 30 seeds of 60 seconds", quote=("labs/demo/README.md", "| [standard.json]"
                                                                                     "(experiments/standard.json) | "
                                                                                     "Every showcase and `terrain-48` "
                                                                                     "(the default crowd), 30 seeds of "
                                                                                     "60 s")),
    dict(say="Chaos: 1.43 touches between two agents a run (a minute)",
         quote=("labs/demo/README.md", "On the standard experiment, 2026-12-04, 2.16 episodes per run: 1.88 between two "
                                       "agents (Swarm 8.4, Bottleneck 8.07, Chaos 1.43")),
    dict(say="tuning cut Chaos's worst seed from five to two", quote=("labs/demo/README.md", "Chaos 5 → 2")),
    dict(say="the goal is zero", quote=("labs/demo/README.md", "The guarantee's acceptance is zero agent-pair episodes "
                                                               "in every run.")),
]


def check(c, by_id) -> None:
    sc.long_enough(c, 350, "clip")
