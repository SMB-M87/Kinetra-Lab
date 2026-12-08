"""Short 04, "Fire is a wall": a camp's fire keeps the hunters off the grazers in its light.

One idea: in Evo no hunter smells or catches a grazer in the light of its tribe's fire, so fire
works as a wall, and a meadow with hunters holds almost half more grazers with fire alone, on
every one of eight seeds (findings). The picture is a camp of seed 1 with Demo's hunters around
it; the ring is the light's reach, six units, drawn from the camp's place in the telemetry.
"""

# Seed 1 with Demo's hunters, stored at five minutes, when two camps have their fire.
WORLDS = [("fire", 300, ["--seed", "1", "--settle", "--hunters", "demo"])]
SHOTS = [("camp", "1080x1920", "follow=camp_fire tribe=1 offset=0,-3 smooth=2 zoom=0:52,700:44 frames=1500",
          ["--load-world", "{work}/fire.world", "--seconds", "60", "--speed", "1"])]

HOOK = ("FOR THESE CREATURES", "FIRE IS A WALL")
LOOP_FRAME = 120
LIGHT = 6  # units, the reach of a fire's light (README)

SCENES = [
    dict(id="hook", shot="camp", start=LOOP_FRAME, lead=0.25, tail=0.3, lines=[
        "For these creatures, fire is a wall."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6"), dict(k="light", a=0.4, b=99)]),
    dict(id="rule", shot="camp", start="on", lead=0.2, tail=0.3, lines=[
        "Not for them. For the hunters. In the light of its tribe's fire, no hunter can smell a grazer, "
        "or catch it.",
        "Inside the ring, a grazer is safe. Outside, it's lunch."],
        overlays=[dict(k="lower", a=-1, b=2.9), dict(k="light", a=-1, b=99, label=True),
                  dict(k="hunters", a="L0+1.6", b=99)]),
    dict(id="run", shot="camp", start="on", lead=0.3, tail=0.3, lines=[
        "And a fed grazer that knows fire, and sees a hunter, runs home to it."],
        overlays=[dict(k="light", a=-1, b=99), dict(k="hunters", a=-1, b=99)]),
    dict(id="proof", shot="camp", start="on", lead=0.3, tail=0.5, lines=[
        "Does it pay? With hunters around, a meadow with fire alone held almost half more grazers. "
        "On every one of eight seeds.",
        "Huts and carts, by the way, added little that a census shows."],
        overlays=[dict(k="light", a=-1, b=99), dict(k="seeds", a="L0+1.2", b=99)]),
    dict(id="end", shot="camp", start="loop", lead=0.3, tail=1.4, lines=[
        "So what should the hunters learn next?"],
        overlays=[dict(k="light", a=-1, b=99), dict(k="end", a="L0+0.4", b=99),
                  dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {}

CLAIMS = [
    dict(say="in the light of its tribe's fire no hunter smells or catches a grazer; the light reaches six units",
         quote=("labs/evo/README.md", "Its light reaches 6 units from the camp's center. In it, no hunter smells or "
                                      "catches a grazer")),
    dict(say="a fed grazer that knows fire and sees a hunter runs home to the fire",
         quote=("labs/evo/README.md", "A fed grazer that knows fire and sees a hunter heads for the fire of its camp")),
    dict(say="with hunters, fire alone: almost half more grazers, on every one of eight seeds",
         quote=("labs/evo/findings.md", "With fire alone a meadow with hunters held more grazers on every one of the "
                                        "eight seeds, almost half more on average",
                "| No `--settle` | 103 to 119 (112) | 48 to 63 (56) |",
                "| `--settle --crafts 1`: fire | 101 to 124 (112) | 65 to 99 (82) |")),
    dict(say="huts and carts added little that a census shows",
         quote=("labs/evo/findings.md", "**Huts and carts add little that a census shows.**")),
]


def camp(d):
    """The camp the camera follows: the burning one nearest the middle of the frame."""
    burning = [c for c in d["camps"] if c["fire"]]
    return min(burning, key=lambda c: (c["p"][0] - 540) ** 2 + (c["p"][1] - 960) ** 2) if burning else None


def check(c, by_id) -> None:
    """A fire burns in the picture, and hunters are in it, while the voice speaks of them."""
    shown = [c.footage("camp").telemetry(s["start"] + k) for s in by_id.values() for k in range(s["frames"])]
    lit = sum(1 for d in shown if camp(d))
    assert lit == len(shown), f"no fire in {len(shown) - lit} of {len(shown)} frames"
    rule = by_id["rule"]
    hunted = [c.footage("camp").telemetry(rule["start"] + k)["hunters"] for k in range(rule["frames"])]
    assert sum(1 for h in hunted if h) >= 0.5 * len(hunted), "few hunters in view while the voice speaks of them"


# ---------------------------------------------------------------- drawing of this short


def draw_light(draw, img, scene, o, t, alpha, age, d):
    """The reach of the fire's light around the camp, from its place and the zoom in the telemetry."""
    import cut
    from edit import FIRE, ease
    burning = camp(d)
    if not burning or alpha <= 0:
        return
    (x, y), r = burning["p"], LIGHT * d["ppu"]
    grow = ease(age / 0.8)
    cut.ring(draw, (x, y), r * (0.6 + 0.4 * grow), FIRE, 0.85 * alpha * grow, 6)
    if o.get("label"):
        cut.tag(draw, x - 200, max(260, y - r - 150), "FIRE LIGHT", f"{LIGHT} units: no hunter catches here",
                alpha * ease((age - 0.6) / 0.4), FIRE)


def draw_hunters(draw, img, scene, o, t, alpha, age, d):
    """A red mark on every hunter in view."""
    import cut
    from edit import RED
    for x, y in d["hunters"]:
        cut.ring(draw, (x, y), 34, RED, 0.9 * alpha, 5)


def draw_seeds(draw, img, scene, o, t, alpha, age, d):
    """The findings' means over eight seeds with hunters: grazers without settling, and with fire alone."""
    import cut
    from edit import FIRE, INK, MUTED, PANEL, RED, ease, font, rgba, spaced
    if alpha <= 0:
        return
    x0, y0, w, h = cut.SAFE_LEFT, 260, cut.SAFE_RIGHT - cut.SAFE_LEFT, 330
    cut.safe((x0, y0, x0 + w, y0 + h), "seeds")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 22, fill=rgba(PANEL, 0.92 * alpha))
    spaced(draw, (x0 + 30, y0 + 44), "WITH HUNTERS · 8 SEEDS · 15 MIN", font(28, "Mono"), rgba(FIRE, alpha), 2, "lm")
    for i, (label, value, color) in enumerate((("NO FIRE", 56, RED), ("FIRE ALONE", 82, FIRE))):
        y = y0 + 110 + i * 90
        grow = ease((age - 0.3 - 0.5 * i) / 0.6)
        draw.text((x0 + 30, y + 26), label, font=font(30, "Black", True), fill=rgba(INK, alpha), anchor="lm")
        bar = (w - 420) * value / 82 * grow
        draw.rounded_rectangle((x0 + 250, y + 4, x0 + 250 + max(bar, 6), y + 48), 10, fill=rgba(color, alpha))
        draw.text((x0 + 270 + bar, y + 26), f"{value}", font=font(40, "Black", True), fill=rgba(color, alpha * grow),
                  anchor="lm")
    draw.text((x0 + 30, y0 + h - 36), "grazers, mean of the census · findings.md", font=font(24, "Medium"),
              fill=rgba(MUTED, alpha), anchor="lm")


OVERLAYS = dict(light=draw_light, hunters=draw_hunters, seeds=draw_seeds)
