"""Short 10, "The life of": one founder of seed 1's settling world, from its first tick to its death.

A calm documentary in one take at real speed: the camera follows the creature the director
picks at the start, and the voice tells what the telemetry says it does: the child at four units
of energy, the piece of wood it carries home, its death at ninety seconds of age, and the fire
its tribe lights after it is gone. Every moment the voice names is found in the telemetry and
checked against when it is said.
"""

SHOTS = [("life", "1080x1920", "follow=grazer tribe=0 at=0,0 keep_in=1 smooth=2.5 zoom=0:62 frames=3900",
          ["--seed", "1", "--settle", "--seconds", "140", "--speed", "1"]),
         # The same world stored at second 95, at tribe 0's camp for its first fire.
         ("fire", "1080x1920", "follow=camp_fire tribe=0 keep_in=1 smooth=2.5 zoom=0:62 frames=600",
          ["--load-world", "{work}/early.world", "--seconds", "30", "--speed", "1"])]
WORLDS = [("early", 95, ["--seed", "1", "--settle"])]

HOOK = ("THE LIFE OF", "ONE CREATURE")
LENGTH = (60, 135)  # a documentary: up to 2:15, under X's 2:20
SUBJECT = 10  # the creature the director picks at frame 0 (checked)

# The moments of its life, as footage frames from the telemetry (checked by check()).
CHILD, CARRY, HOME, DEATH, FIRE = 994, 1822, 2047, 2700, 3040
FIRE_SHOT = 190  # the same first fire in the shot "fire"

LIFE = dict(k="life", a=-1, b=99)

SCENES = [
    dict(id="hook", shot="life", start=0, lead=0.3, tail=0.4, lines=[
        "This is the life of one creature, from birth to death."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6"), dict(k="name", a=0.6, b=99)]),
    dict(id="born", shot="life", start="on", lead=0.3, tail=0.5, lines=[
        "Its number is ten. It appears at second zero, in a meadow, with forty-seven others.",
        "Founders aren't born, exactly. They just appear. Very efficient."],
        overlays=[dict(k="lower", a=-1, b=3.0), dict(k="name", a=-1, b=99), dict(LIFE, a=3.2)]),
    dict(id="brain", shot="life", start="on", lead=0.4, tail=0.5, lines=[
        "Its brain is a tiny neural network, and it has been to school: it learned to move by copying "
        "the agents of my other labs.",
        "It eats the food it touches. It pays energy to live, and more to move fast."],
        overlays=[LIFE]),
    dict(id="child", shot="life", start="on", cue=CHILD + 15, tail=0.6, lines=[
        "Second thirty-three. Four units of energy, and it has a child. That costs it two.",
        "The child carries its genes, each with an eight percent chance of a change."],
        overlays=[LIFE, dict(k="moment", text="A CHILD", sub="at 4 units of energy", at=CHILD, b=99)]),
    dict(id="work", shot="life", start="on", cue=CARRY + 10, tail=0.4, lines=[
        "Second sixty. It picks up a piece of wood, and carries it home, to its tribe's camp.",
        "Its tribe has no fire yet. Nobody here knows how."],
        overlays=[LIFE, dict(k="moment", text="WOOD", sub="carried home", at=CARRY, b=99)]),
    dict(id="old", shot="life", start="on", cue=DEATH - 230, tail=0.2, lines=[
        "Creatures here die at zero energy, or at ninety seconds of age. It still has energy to spare."],
        overlays=[LIFE]),
    dict(id="death", shot="life", start="on", cue=DEATH + 12, tail=0.8, lines=[
        "Second ninety. Number ten dies of old age. One child. One piece of wood."],
        overlays=[LIFE]),
    dict(id="fire", shot="fire", start=FIRE_SHOT - 25, lead=1.2, tail=0.6, lines=[
        "Eleven seconds later, its tribe lights its first fire. Number ten never saw it."],
        overlays=[dict(k="fire", a=-1, b=99)]),
    dict(id="end", shot="life", start="on", lead=0.3, tail=1.6, lines=[
        "Ninety seconds. What would you have done with them?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {
    "Its number is ten. It appears at second zero, in a meadow, with forty-seven others.":
        "Its number is 10. It appears at second 0, in a meadow, with 47 others.",
    "Second thirty-three. Four units of energy, and it has a child. That costs it two.":
        "Second 33. 4 units of energy, and it has a child. That costs it 2.",
    "The child carries its genes, each with an eight percent chance of a change.":
        "The child carries its genes, each with an 8 % chance of a change.",
    "Second sixty. It picks up a piece of wood, and carries it home, to its tribe's camp.":
        "Second 60. It picks up a piece of wood, and carries it home, to its tribe's camp.",
    "Creatures here die at zero energy, or at ninety seconds of age. It still has energy to spare.":
        "Creatures here die at 0 energy, or at 90 seconds of age. It still has energy to spare.",
    "Second ninety. Number ten dies of old age. One child. One piece of wood.":
        "Second 90. Number 10 dies of old age. One child. One piece of wood.",
    "Eleven seconds later, its tribe lights its first fire. Number ten never saw it.":
        "11 seconds later, its tribe lights its first fire. Number 10 never saw it.",
    "Ninety seconds. What would you have done with them?": "90 seconds. What would you have done with them?",
}

CLAIMS = [
    dict(say="its brain is a tiny neural network that learned to move by copying the other labs",
         quote=("labs/evo/README.md", "Small creatures, each steered by a tiny neural network, first learn to move by "
                                      "copying the AI of the other labs")),
    dict(say="it eats what it touches, pays energy to live and more to move fast; a child at four units, costing "
             "two; genes change with a chance of 8 %; it dies at zero energy or at 90 seconds of age",
         quote=("labs/evo/README.md", "eats the food it touches, and pays energy for living and, with the square of "
                                      "its speed, for moving. At four units of energy it has a child, which costs two "
                                      "and which carries its genome with each gene changed with a chance of 8 %. It "
                                      "dies at zero energy or at 90 seconds of age.")),
    dict(say="every moment of its life, and the fire eleven seconds after", measure="the shot's telemetry"),
]


def second(frame: int, c) -> int:
    return int(c.footage("life").track[frame]["tick"] / 60)


def check(c, by_id) -> None:
    track = c.footage("life").track
    life = [d.get("sub", {}) for d in track]
    assert life[0]["id"] == SUBJECT and track[0]["pop"] == 48 and life[0]["age"] == 0, "not founder 10 at second 0"
    # Its life: the same creature to DEATH, and another subject after.
    assert all(s.get("id") == SUBJECT for s in life[:DEATH]) and life[DEATH].get("id") != SUBJECT
    last = life[DEATH - 1]
    assert last["age"] > 89.9 and last["energy"] > 0, "number ten did not die of old age"
    assert (last["children"], second(DEATH, c)) == (1, 90)
    assert life[CHILD]["children"] == 1 and life[CHILD - 1]["children"] == 0 and second(CHILD, c) == 33
    assert life[CARRY]["wood"] == 1 and life[CARRY - 1]["wood"] == 0 and second(CARRY, c) == 60
    assert life[HOME]["wood"] == 0 and track[HOME]["t"]["delivered"] > track[HOME - 1]["t"]["delivered"], \
        "the wood was not delivered"
    carried = sum(1 for a, b in zip(life[:DEATH], life[1:DEATH]) if b["wood"] + b["stone"] > a["wood"] + a["stone"])
    assert carried == 1, f"it picked up {carried} pieces"
    assert all(d["knowing"][0] == 0 for d in track[:DEATH]), "someone knew fire while it lived"
    fire = next(d for d in track if any(e[0] == 2 and e[1] == 0 for e in d["ev"]))
    assert fire["f"] == FIRE and second(FIRE, c) - 90 == 11, f"the fire at frame {fire['f']}"
    # The epilogue's shot is the same world, stored at second 95: the same fire, in view.
    lit = next(d for d in c.footage("fire").track if any(e[0] == 2 and e[1] == 0 for e in d["ev"]))
    assert lit["f"] == FIRE_SHOT and lit["tick"] == track[FIRE]["tick"], "the stored world lights another fire"
    assert any(camp["fire"] and camp["tribe"] == 0 for camp in lit["camps"]), "the fire is not in view"
    # Each moment is on screen when the voice names it, and not long before.
    for scene, frame in (("child", CHILD), ("work", CARRY), ("death", DEATH), ("fire", FIRE_SHOT)):
        s = by_id[scene]
        spoken = s["start"] + round(s["line_starts"][0] * c.FPS)
        assert frame <= spoken <= frame + 60, f"{scene}: said at frame {spoken}, happened at {frame}"
    order = sorted(by_id.values(), key=lambda s: s["at"])
    for a, b in zip(order, order[1:]):
        if b["shot"] == a["shot"]:
            assert b["start"] == a["start"] + a["frames"], f"{b['id']} does not follow {a['id']}"


# ---------------------------------------------------------------- drawing of this short


def mine(d):
    sub = d.get("sub")
    return sub if sub and sub["id"] == SUBJECT else None


def draw_name(draw, img, scene, o, t, alpha, age, d):
    import cut
    if mine(d):
        cut.draw_tag_on_subject(draw, d, dict(text="NO. 10", sub="a founder of tribe 0"), alpha)


def draw_life(draw, img, scene, o, t, alpha, age, d):
    """Its life in numbers, from the telemetry: age, energy, children; a cross once it is gone."""
    import cut
    from edit import ACCENT, FIRE, INK, MUTED, PANEL, RED, font, rgba, spaced
    sub = mine(d)
    x0, y0, w, h = cut.SAFE_LEFT, 230, cut.SAFE_RIGHT - cut.SAFE_LEFT, 150
    cut.safe((x0, y0, x0 + w, y0 + h), "life")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 20, fill=rgba(PANEL, 0.88 * alpha))
    spaced(draw, (x0 + 28, y0 + 36), "NO. 10", font(30, "Mono"), rgba(ACCENT, alpha), 3, "lm")
    if not sub:
        spaced(draw, (x0 + 28, y0 + 100), "DIED AT 1:30, OF OLD AGE", font(40, "Black", True), rgba(MUTED, alpha),
               2, "lm")
        return
    cut.ring(draw, sub["p"], max(34, d["ppu"] * 0.9), ACCENT, 0.8 * alpha, 4)  # which one it is
    cells = [("AGE", cut.mmss(sub["age"]), INK), ("ENERGY", f"{sub['energy']:.1f}", FIRE),
             ("CHILDREN", str(sub["children"]), ACCENT), ("CARRIES", "WOOD" if sub["wood"] else "-", INK)]
    for i, (label, value, color) in enumerate(cells):
        x = x0 + 28 + i * (w - 40) / 4
        draw.text((x, y0 + 74), label, font=font(22, "Bold"), fill=rgba(MUTED, alpha), anchor="lm")
        spaced(draw, (x, y0 + 114), value, font(40, "Black", True), rgba(color, alpha), 1, "lm")
    # Energy against the four units at which it has a child.
    bar = min(sub["energy"], 4) / 4
    draw.rectangle((x0 + 28, y0 + h - 12, x0 + 28 + (w - 56) * bar, y0 + h - 6),
                   fill=rgba(RED if sub["energy"] < 0.5 else FIRE, alpha))


def draw_moment(draw, img, scene, o, t, alpha, age, d):
    """A label on the subject from the frame `at` of the footage on."""
    import cut
    if mine(d) and d["f"] >= o["at"]:
        cut.draw_tag_on_subject(draw, d, o, alpha)


def draw_fire(draw, img, scene, o, t, alpha, age, d):
    """Tribe 0's first fire, ringed where it burns."""
    import cut
    from edit import FIRE
    for camp in d["camps"]:
        if camp["fire"] and camp["tribe"] == 0:
            cut.ring(draw, camp["p"], 90, FIRE, alpha, 6)
            cut.tag(draw, camp["p"][0] - 200, max(260, camp["p"][1] - 260), "FIRST FIRE", "tribe 0, second 101",
                    alpha, FIRE)
            return


OVERLAYS = dict(name=draw_name, life=draw_life, moment=draw_moment, fire=draw_fire)
