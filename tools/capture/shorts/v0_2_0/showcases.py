from __future__ import annotations


def pair(lab: str, scene: str, crop: str) -> list[tuple[str, str, str]]:
    return [("on", f"short-{lab}-{scene}-on-clip", crop), ("off", f"short-{lab}-{scene}-off-clip", crop)]


def stack_y(height: int) -> tuple[int, int]:
    top = max(110, min(300, 1540 - 2 * height - 10))
    return top, top + height + 10


def panels(on_title: str, on_sub: str, off_title: str, off_sub: str) -> tuple[dict, dict]:
    return (dict(title=on_title, sub=on_sub, color="ACCENT", clock=False),
            dict(title=off_title, sub=off_sub, color="RED", clock=False))


GUESS_PANELS = (dict(title="A", sub="old code or new?", color="FIRE", clock=False),
                dict(title="B", sub="old code or new?", color="FIRE", clock=False))


def header(text: str, sub: str) -> dict:
    return dict(k="header", text=text, sub=sub, a=-1, b=99)


def label(text: str, sub: str | None, a, b=99, color: str = "ACCENT", x: int = 60, y: int = 250) -> dict:
    return dict(k="label", x=x, y=y, text=text, sub=sub, color=color, a=a, b=b)


def hook_overlays() -> list[dict]:
    return [dict(k="hook", a=-1.0, b="end+1"), dict(k="lower", a="end-0.1", b="end+3.2")]


def end_overlays() -> list[dict]:
    return [dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]


def long_enough(c, frames: int, *names: str) -> None:
    for name in names:
        assert len(c.footage(name)) >= frames, f"{name} has {len(c.footage(name))} frames, fewer than {frames}"


def same_length(c, a: str, b: str) -> None:
    assert len(c.footage(a)) == len(c.footage(b)), f"{a} and {b} differ in length"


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
LEGACY_NUMBERS = dict(
    say="over thirty seeds of every showcase, the old code bumped four times as often and finished a third fewer "
        "trips",
    quote=("labs/demo/README.md", "2.30 against 10.15 episodes per run",
           "−37.0 % [−37.6, −36.4] legs per minute over the nine scenarios with legs",
           "| [avoidance.json](experiments/avoidance.json) | The same, reciprocal avoidance and legacy steering"))
assert 10.15 / 2.30 > 4
NUMBERS_LABEL = ("4× THE BUMPS", "a third fewer trips, over 30 seeds")
SLOT_CLAIM = dict(say="the old code kept its agents more than twice as far from their places",
                  quote=("labs/demo/README.md", "the formation error is 0.32 against 0.76 units, +140 %",
                         "30 seeds of 60 s"))
assert 0.76 / 0.32 > 2
LEGACY_SEEKS = dict(say="the old code seeks one point after another instead of tracking its place",
                    quote=("labs/demo/README.md", "**Legacy steering** seeks a point and has no preferred velocity, "
                                                  "so its agents keep their legs, to their assigned slots."))

I4SIM_SAFETY = dict(say="nobody crashes either way: SAFETY STOP stops movers short instead of touching",
                    quote=("labs/i4sim/blueprints/README.md", "`motion.safetyStop` | boolean, `true` | SAFETY STOP, "
                                                              "as in DEBUG → MOTION: movers stop short instead of "
                                                              "touching"))
I4SIM_OFF_BY_DEFAULT = dict(say="each traffic rule is a switch in DEBUG → TRAFFIC",
                            quote=("labs/i4sim/README.md", "Each is off by default, in DEBUG → TRAFFIC"))


def traffic_panels(rule: str) -> tuple[dict, dict]:
    return panels(f"WITH {rule}", "the showcase as it ships", f"{rule}: DELETED", "same robots, same start")


DEMO_AIDS_CLAIM = dict(say="the aids layer draws each agent's trail (grey) and its encounters (pink rings); it changes "
                           "no motion",
                       quote=("labs/demo/README.md", "FORCES and AIDS are recorded only while shown, change no motion",
                              "AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES)"))
I4SIM_AIDS_CLAIM = dict(say="the pink frames show whom each robot is watching: what its steering took into account",
                        quote=("labs/i4sim/README.md", "The AIDS layer shows what its steering took into account in "
                                                       "the last tick"))


def aids_label(ys: tuple[int, int], lab: str, a, b=99, sub: str | None = None) -> dict:
    sub = sub or ("grey: where each one has been" if lab == "demo" else "pink: whom each robot watches")
    return seam_label(ys, "AIDS LAYER", sub, a, b)



def explainer(*, panel_y: int, header: dict, hook_at: int, hook: str | list, beats: list[tuple],
              end: str | list) -> list[dict]:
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
    at = at or ("lower" if color == "RED" else "seam")
    y = {"upper": ys[0] + 140, "lower": ys[1] + 140, "seam": ys[1] - 150}[at]
    return label(text, sub, a, b, color, x=2000, y=y)


def stuck_timer(ys: tuple[int, int], frame: int, a=-1, b=99) -> dict:
    return dict(k="timer", x=2000, y=ys[1] + 140, text="STUCK {t}", sub="no crash, no progress", color="RED",
                a=a, b=b, **{"from": frame})


DEMO_CROP, DEMO_HEIGHT = "784:512:88:14", 706
I4SIM_CROPS = {
    "junction-crossing": ("560:370:160:70", 714),
    "corridor-passing": ("600:340:180:75", 612),
    "corridor-recovery": ("600:340:180:75", 612),
    "predictive-passing": ("600:300:180:110", 540),
    "h-crossing": ("600:366:180:72", 658),
    "make-way": ("880:400:40:80", 490),
}


def i4sim_capture(name: str, scene: str) -> tuple[str, str, str]:
    return (name, f"i4sim-showcase-{scene}-clip", I4SIM_CROPS[scene][0])


def i4sim_pair(scene: str) -> list[tuple[str, str, str]]:
    return pair("i4sim", scene, I4SIM_CROPS[scene][0])
