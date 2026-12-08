"""Short 06, "The lazy ones win": work pays the tribe, but not the worker.

One idea, from Evo's findings on diligence: with hunters, a meadow of diligent grazers holds
more of them than a lazy one, yet when diligence can evolve it falls, in 45 of 48 runs, because
a fire shelters and a field feeds whoever comes, worker or not. The picture is a carrier of
seed 1's settling world with hunters, followed from the telemetry; the numbers are the findings'.
"""

# Seed 1 with Demo's hunters and the ladder up to the wheel, as the findings measured it,
# stored at ten minutes, when the camps have their fire, huts and fields.
WORLDS = [("lazy", 600, ["--seed", "1", "--settle", "--hunters", "demo", "--crafts", "4"])]
SHOTS = [("carry", "1080x1920", "follow=carrier keep_in=1 smooth=2.5 zoom=0:58,900:50 frames=1500",
          ["--load-world", "{work}/lazy.world", "--seconds", "60", "--speed", "1"])]

HOOK = ("IN THIS SIMULATION", "THE LAZY ONES WIN")
LOOP_FRAME = 150

SCENES = [
    dict(id="hook", shot="carry", start=LOOP_FRAME, lead=0.25, tail=0.3, lines=[
        "In this simulation, the lazy ones win."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6")]),
    dict(id="trait", shot="carry", start="on", lead=0.2, tail=0.3, lines=[
        "These grazers carry wood and stone home to their camp. How hard each one works is a trait: diligence.",
        "And children inherit it, with a small random step."],
        overlays=[dict(k="lower", a=-1, b=2.9), dict(k="working", text="WORKING", sub="carries to its camp",
                                                        a=3.0, b="L1+1.5")]),
    dict(id="tribe", shot="carry", start="on", lead=0.3, tail=0.3, lines=[
        "Work pays the tribe. With hunters, a meadow of diligent grazers held a hundred and ten of them. "
        "A lazy meadow, seventy-eight."],
        overlays=[dict(k="stat", title="WORK PAYS THE TRIBE", sub="grazers with hunters, 8 seeds",
                       rows=[("DILIGENT", 110, "ACCENT"), ("LAZY", 78, "RED")], a="L0+1.0", b=99)]),
    dict(id="worker", shot="carry", start="on", lead=0.3, tail=0.3, lines=[
        "But let diligence evolve, and it falls. In forty-five of forty-eight runs.",
        "The fire shelters everyone. The field feeds everyone. So whoever carries less gets the same shelter, "
        "and more time to eat."],
        overlays=[dict(k="stat", title="DILIGENCE FELL", sub="runs that ended below their founders",
                       rows=[("FELL", 45, "RED"), ("DID NOT", 3, "ACCENT")], a="L0+1.4", b="L1+0.6")]),
    dict(id="rules", shot="carry", start="on", lead=0.3, tail=0.4, lines=[
        "Nothing in the rules says be lazy. They just don't pay for work."],
        overlays=[]),
    dict(id="end", shot="carry", start="loop", lead=0.3, tail=1.4, lines=[
        "So how would you make work pay?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {
    "Work pays the tribe. With hunters, a meadow of diligent grazers held a hundred and ten of them. "
    "A lazy meadow, seventy-eight.":
        "Work pays the tribe. With hunters, a meadow of diligent grazers held 110 of them. A lazy meadow, 78.",
    "But let diligence evolve, and it falls. In forty-five of forty-eight runs.":
        "But let diligence evolve, and it falls. In 45 of 48 runs.",
}

CLAIMS = [
    dict(say="grazers carry wood and stone to their camp; how much is diligence, a trait",
         quote=("labs/evo/README.md", "| Diligence | How much a grazer of a settling world works, from 0 (never) to 1 "
                                      "(however hungry). It is a trait of a line beside its brain: a child has its "
                                      "parent's, changed by a small random step, so it evolves.")),
    dict(say="with hunters, diligent meadows held 110 grazers, lazy ones 78",
         quote=("labs/evo/findings.md", "With hunters and a fixed diligence, a meadow of diligent grazers held 110 of "
                                        "them and a meadow of lazy ones 78")),
    dict(say="when diligence evolves it falls, in 45 of 48 runs",
         quote=("labs/evo/findings.md", "When diligence evolves it falls, from every start: 45 of the 48 runs ended "
                                        "below the diligence of their founders.")),
    dict(say="the fire shelters everyone, the field feeds everyone, so the one who carries less eats more",
         quote=("labs/evo/findings.md", "A fire keeps hunters off every grazer in its light and a field feeds "
                                        "whoever comes to eat, so a grazer that leaves the carrying to others has the "
                                        "same shelter and food and more time to eat.")),
]


def check(c, by_id) -> None:
    """The label WORKING is on screen while the voice speaks of carrying (it shows only while the
    subject carries); the subject lives through the hook and the end."""
    trait = by_id["trait"]
    shown = [c.footage("carry").telemetry(trait["start"] + k).get("sub", {}) for k in range(trait["frames"])]
    carrying = sum(1 for s in shown if carries(s))
    assert carrying >= 0.3 * len(shown), f"the subject carries in only {carrying} of {len(shown)} frames"
    for scene in (by_id["hook"], by_id["end"]):
        assert c.subject_lives(scene), f"{scene['id']}: the subject is lost"


def carries(sub: dict) -> bool:
    return sub.get("wood", 0) + sub.get("stone", 0) > 0


# ---------------------------------------------------------------- drawing of this short


def draw_working(draw, img, scene, o, t, alpha, age, d):
    """The subject's label, only while it carries something."""
    import cut
    if carries(d.get("sub", {})):
        cut.draw_tag_on_subject(draw, d, o, alpha)


def draw_stat(draw, img, scene, o, t, alpha, age, d):
    """Two numbers from the findings as bars: o["rows"] of (label, value, color)."""
    import cut
    from edit import INK, MUTED, PANEL, ease, font, rgba, spaced
    import edit
    if alpha <= 0:
        return
    x0, y0, w, h = cut.SAFE_LEFT, 250, cut.SAFE_RIGHT - cut.SAFE_LEFT, 330
    cut.safe((x0, y0, x0 + w, y0 + h), o["title"])
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 22, fill=rgba(PANEL, 0.92 * alpha))
    spaced(draw, (x0 + 30, y0 + 46), o["title"], font(36, "Black", True), rgba(INK, alpha), 3, "lm")
    top = max(v for _, v, _ in o["rows"])
    for i, (label, value, color) in enumerate(o["rows"]):
        rgb = getattr(edit, color)
        y = y0 + 106 + i * 86
        grow = ease((age - 0.3 - 0.5 * i) / 0.6)
        draw.text((x0 + 30, y + 26), label, font=font(30, "Black", True), fill=rgba(INK, alpha), anchor="lm")
        bar = (w - 420) * value / top * grow
        draw.rounded_rectangle((x0 + 250, y + 4, x0 + 250 + max(bar, 6), y + 48), 10, fill=rgba(rgb, alpha))
        draw.text((x0 + 270 + bar, y + 26), str(value), font=font(40, "Black", True), fill=rgba(rgb, alpha * grow),
                  anchor="lm")
    draw.text((x0 + 30, y0 + h - 34), o["sub"] + " · findings.md", font=font(24, "Medium"),
              fill=rgba(MUTED, alpha), anchor="lm")


OVERLAYS = dict(stat=draw_stat, working=draw_working)
