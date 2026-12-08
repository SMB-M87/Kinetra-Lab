"""The parts that the showcase shorts (11 to 36) share: one or two per showcase of Demo and i4sim.

Each showcase has an *explainer*, a *comparison*, or both. An explainer shows the lab's own clip
from the gallery as a panel and tells what the scene is about (like 02 and 07), with a conflict
as its hook. A comparison stacks two clips of the same scene from the same step, from
kinetra_capture's shorts gallery (shorts.h): the lab as it runs, and the same scene with one rule
switched off, so the difference is the rule. The comparisons come in two series:

- *Guess which one is my old code* (Demo): Demo's reciprocal avoidance against its legacy
  steering, labelled A and B until a beat reveals which is which; the old one is above in some
  and below in others, so the answer is not always the same.
- *I deleted one rule* (i4sim): the scene as it ships above, the same scene with one traffic
  rule off below, and a counter that runs while the robots below stand stuck.

The facts the series share are here, with their quotes, so every short says the same numbers
the same way.
"""
from __future__ import annotations

# Where a comparison takes its two clips: kinetra_capture's scenes `short-<lab>-<scene>-on-clip`
# and `-off-clip`, cropped alike.


def pair(lab: str, scene: str, crop: str) -> list[tuple[str, str, str]]:
    """The CAPTURES of a comparison: ("on", ...) and ("off", ...), the same crop of each."""
    return [("on", f"short-{lab}-{scene}-on-clip", crop), ("off", f"short-{lab}-{scene}-off-clip", crop)]


def stack_y(height: int) -> tuple[int, int]:
    """The tops of two stacked clips `height` pixels high, a 10-pixel seam between them, as
    high as the hook allows and low enough that the lower one ends near the captions."""
    top = max(110, min(300, 1540 - 2 * height - 10))
    return top, top + height + 10


def panels(on_title: str, on_sub: str, off_title: str, off_sub: str) -> tuple[dict, dict]:
    """The labels of the two clips, the rule on and off: on in the accent color, off in red."""
    return (dict(title=on_title, sub=on_sub, color="ACCENT", clock=False),
            dict(title=off_title, sub=off_sub, color="RED", clock=False))


# Before the reveal of a guess: the upper clip is A, the lower B.
GUESS_PANELS = (dict(title="A", sub="old code or new?", color="FIRE", clock=False),
                dict(title="B", sub="old code or new?", color="FIRE", clock=False))


def header(text: str, sub: str) -> dict:
    return dict(k="header", text=text, sub=sub, a=-1, b=99)


def label(text: str, sub: str | None, a, b=99, color: str = "ACCENT", x: int = 60, y: int = 250) -> dict:
    return dict(k="label", x=x, y=y, text=text, sub=sub, color=color, a=a, b=b)


def hook_overlays() -> list[dict]:
    """The hook from before the first frame to a second after its line, then who speaks."""
    return [dict(k="hook", a=-1.0, b="end+1"), dict(k="lower", a="end-0.1", b="end+3.2")]


def end_overlays() -> list[dict]:
    return [dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]


def long_enough(c, frames: int, *names: str) -> None:
    """The clips are as long as the script expects (30 frames a second after shoot.py)."""
    for name in names:
        assert len(c.footage(name)) >= frames, f"{name} has {len(c.footage(name))} frames, fewer than {frames}"


def same_length(c, a: str, b: str) -> None:
    """The two clips of a comparison record the same steps (shorts.h), so they last as long."""
    assert len(c.footage(a)) == len(c.footage(b)), f"{a} and {b} differ in length"


# ---------------------------------------------------------------- Demo: guess which one is my old code

# The same showcase under Kinetra's reciprocal avoidance (the default) and under legacy steering,
# Demo's earlier force-based steering, which the voice calls my old code.
NEW_CODE = ("NEW CODE", "each takes half of every dodge")
OLD_CODE = ("OLD CODE", "forces push agents apart")
DEMO_PANELS = panels(*NEW_CODE, *OLD_CODE)

LEGACY_CLAIMS = [
    dict(say="the old code is legacy steering, Demo's switch AVOIDANCE: RECIPROCAL or LEGACY",
         quote=("labs/demo/README.md", "| MOTION | AVOIDANCE (RECIPROCAL or LEGACY)",
                "`\"avoidance\": \"legacy\"` for legacy steering instead of reciprocal avoidance")),
    dict(say="the old code's forces push agents apart: it separates, the new one does not",
         quote=("labs/demo/README.md", "Look-ahead and separation are read by legacy steering alone")),
    dict(say="in the new code each agent takes half of every dodge (reciprocal avoidance)",
         quote=("external/Kinetra/docs/engine/navigation.md", "Cooperative neighbors share pairwise corrections "
                                                              "equally")),
]
# The measurement over every showcase, 30 seeds of 60 s: legacy touches more than four times as
# often (10.15 against 2.30 contact episodes a run) and finishes 37 % fewer legs a minute.
LEGACY_NUMBERS = dict(
    say="over thirty seeds of every showcase, the old code bumped four times as often and finished a third fewer "
        "trips",
    quote=("labs/demo/README.md", "2.30 against 10.15 episodes per run",
           "−37.0 % [−37.6, −36.4] legs per minute over the nine scenarios with legs",
           "| [avoidance.json](experiments/avoidance.json) | The same, reciprocal avoidance and legacy steering"))
assert 10.15 / 2.30 > 4
NUMBERS_LABEL = ("4× THE BUMPS", "a third fewer trips, over 30 seeds")
# Fleet and Swarm measure how far agents stray from their places: 0.76 against 0.32 units.
SLOT_CLAIM = dict(say="the old code kept its agents more than twice as far from their places",
                  quote=("labs/demo/README.md", "the formation error is 0.32 against 0.76 units, +140 %",
                         "30 seeds of 60 s"))
assert 0.76 / 0.32 > 2
LEGACY_SEEKS = dict(say="the old code seeks one point after another instead of tracking its place",
                    quote=("labs/demo/README.md", "**Legacy steering** seeks a point and has no preferred velocity, "
                                                  "so its agents keep their legs, to their assigned slots."))

# ---------------------------------------------------------------- i4sim: I deleted one rule

I4SIM_SAFETY = dict(say="nobody crashes either way: SAFETY STOP stops movers short instead of touching",
                    quote=("labs/i4sim/blueprints/README.md", "`motion.safetyStop` | boolean, `true` | SAFETY STOP, "
                                                              "as in DEBUG → MOTION: movers stop short instead of "
                                                              "touching"))
I4SIM_OFF_BY_DEFAULT = dict(say="each traffic rule is a switch in DEBUG → TRAFFIC",
                            quote=("labs/i4sim/README.md", "Each is off by default, in DEBUG → TRAFFIC"))


def traffic_panels(rule: str) -> tuple[dict, dict]:
    """The labels of an i4sim comparison: the scene as it ships, and with its rule deleted."""
    return panels(f"WITH {rule}", "the showcase as it ships", f"{rule}: DELETED", "same robots, same start")


# ---------------------------------------------------------------- the AIDS layer

# Doorway, Corridor, Crossing and every i4sim comparison show the AIDS layer for every body
# (shorts.cpp): what steering took into account in the last tick. In Demo the trails and the
# pink rings of an encounter stand out at this size, in i4sim the pink frame of the neighbor
# each mover answers.
DEMO_AIDS_CLAIM = dict(say="the aids layer draws each agent's trail (grey) and its encounters (pink rings); it changes "
                           "no motion",
                       quote=("labs/demo/README.md", "FORCES and AIDS are recorded only while shown, change no motion",
                              "AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES)"))
I4SIM_AIDS_CLAIM = dict(say="the pink frames show whom each robot is watching: what its steering took into account",
                        quote=("labs/i4sim/README.md", "The AIDS layer shows what its steering took into account in "
                                                       "the last tick"))


def aids_label(ys: tuple[int, int], lab: str, a, b=99, sub: str | None = None) -> dict:
    """The label that names the AIDS layer, above the seam, and what its voice points out."""
    sub = sub or ("grey: where each one has been" if lab == "demo" else "pink: whom each robot watches")
    return seam_label(ys, "AIDS LAYER", sub, a, b)


# ---------------------------------------------------------------- the forms


def explainer(*, panel_y: int, header: dict, hook_at: int, hook: str | list, beats: list[tuple],
              end: str | list) -> list[dict]:
    """The scenes of an explainer over one looping clip named "clip": the hook on the clip at
    footage frame `hook_at`, then the clip from its start, a beat at a time, each beat
    (id, lines, labels) running on from the one before, then the question and the end card.
    Labels go above the clip, at y 250. A hook or end may be several lines; a number among
    lines is a pause."""
    where = dict(panel="clip", panel_y=panel_y)
    scenes = [dict(id="hook", **where, start=hook_at, lead=0.25, tail=0.2, lines=_lines(hook),
                   overlays=hook_overlays())]
    for k, (name, lines, labels) in enumerate(beats):
        overlays = [header] + ([dict(k="lower", a=-1, b=2.9)] if k == 0 else []) + list(labels)
        scenes.append(dict(id=name, **where, start=0 if k == 0 else "on", lead=0.2 if k == 0 else 0.3, tail=0.3,
                           lines=lines, overlays=overlays))
    scenes.append(dict(id="end", **where, start="on", lead=0.3, tail=1.4, lines=_lines(end),
                       overlays=end_overlays()))
    return scenes


def comparison(*, panels: tuple[dict, dict], hook_at: int, hook: str | list, beats: list[tuple],
               end: str | list, reveal: int | None = None, old_on_top: bool = False,
               keep: tuple[int, dict] | None = None) -> list[dict]:
    """The scenes of a comparison of the clips "on" and "off", stacked: the hook at footage
    frame `hook_at`, where they differ most, then both from their first frame, a beat at a time
    (id, lines, labels), then the question and the end card. With `reveal`, the clips are A and
    B until beat number `reveal`; `old_on_top` puts "off" above. `keep` (beat number, overlay)
    shows the overlay from that beat to the end, such as a stuck_timer."""
    stack = ("off", "on") if old_on_top else ("on", "off")
    shown = (panels[1], panels[0]) if old_on_top else panels

    def where(k: int) -> dict:
        hidden = reveal is not None and k < reveal
        return dict(stack=stack, panels=GUESS_PANELS if hidden else shown)

    scenes = [dict(id="hook", **where(-1), start=hook_at, lead=0.25, tail=0.2, lines=_lines(hook),
                   overlays=hook_overlays())]

    def kept(k: int) -> list[dict]:
        if keep is None or k < keep[0]:
            return []
        return [keep[1] if k == keep[0] else dict(keep[1], a=-1)]

    for k, (name, lines, labels) in enumerate(beats):
        scenes.append(dict(id=name, **where(k), start=0 if k == 0 else "on", lead=0.2 if k == 0 else 0.3, tail=0.3,
                           lines=lines, overlays=list(labels) + kept(k)))
    scenes.append(dict(id="end", **where(len(beats)), start="on", lead=0.3, tail=1.4, lines=_lines(end),
                       overlays=kept(len(beats)) + end_overlays()))
    return scenes


def _lines(text: str | list) -> list:
    return [text] if isinstance(text, str) else list(text)


def seam_label(ys: tuple[int, int], text: str, sub: str | None, a, b=99, color: str = "ACCENT",
               at: str | None = None) -> dict:
    """A label at the right of two stacked clips: `at` "upper" or "lower" in that clip under its
    panel label, or else just above the seam. A red label, about the clip with the rule off,
    goes into the lower clip unless `at` says otherwise."""
    at = at or ("lower" if color == "RED" else "seam")
    y = {"upper": ys[0] + 140, "lower": ys[1] + 140, "seam": ys[1] - 150}[at]
    return label(text, sub, a, b, color, x=2000, y=y)


def stuck_timer(ys: tuple[int, int], frame: int, a=-1, b=99) -> dict:
    """A red counter in the lower clip that runs from footage frame `frame`, where its robots
    stand stuck: nobody crashes, and nobody moves."""
    return dict(k="timer", x=2000, y=ys[1] + 140, text="STUCK {t}", sub="no crash, no progress", color="RED",
                a=a, b=b, **{"from": frame})


# ---------------------------------------------------------------- crops of the 960 x 540 clips

# Demo's field, frame and all, without the status line: 1080 x 706 on the upright frame.
DEMO_CROP, DEMO_HEIGHT = "784:512:88:14", 706
# i4sim's showcase floors, without the description and status lines below them.
I4SIM_CROPS = {
    "junction-crossing": ("560:370:160:70", 714),
    "corridor-passing": ("600:340:180:75", 612),
    "corridor-recovery": ("600:340:180:75", 612),
    "predictive-passing": ("600:300:180:110", 540),
    "h-crossing": ("600:366:180:72", 658),  # above the description line
    "make-way": ("880:400:40:80", 490),
}


def i4sim_capture(name: str, scene: str) -> tuple[str, str, str]:
    """A CAPTURES entry of the gallery's clip of i4sim's showcase scene `scene`."""
    return (name, f"i4sim-showcase-{scene}-clip", I4SIM_CROPS[scene][0])


def i4sim_pair(scene: str) -> list[tuple[str, str, str]]:
    return pair("i4sim", scene, I4SIM_CROPS[scene][0])
