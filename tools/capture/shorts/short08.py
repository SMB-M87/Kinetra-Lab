"""Short 08, "Fire to mine": one tribe of Evo climbs the ladder of crafts, in time-lapse.

One idea: in fifteen and a half simulated minutes a settling tribe goes from its first fire to a
mine, and the film shows both clocks, theirs (the simulation's ticks) and ours (the video's).
The order of the crafts is in the rules, a ladder; when each is found is the tribe's own. Every
time the voice says is checked against the telemetry of this very shot.
"""

# Seed 1's settling world from its start, the camera on tribe 0's first camp, then out to its mine.
# Slow up to the first fire, fast up the ladder, slow again once the mine is open.
SHOTS = [("lapse", "1080x1920",
          "follow=camp_industry tribe=0 keep_in=1 smooth=1.5 zoom=0:46,600:46,690:30 "
          "speed=0:20,240:20,300:74,640:74,700:6 frames=1360",
          ["--seed", "1", "--settle", "--seconds", "1300", "--speed", "1"])]

HOOK = ("FROM FIRST FIRE", "TO A MINE")

# The crafts of the ladder as the film names them, with the telemetry event that shows each:
# (kind, craft) of evo::EventKind and evo::Craft; fire is a fire lit, carts the wheel found, the
# others are built.
LADDER = [("FIRE", (2, 1)), ("HUTS", (4, 2)), ("FIELDS", (4, 4)), ("CARTS", (1, 8)), ("KILNS", (4, 16)), ("ENGINES", (4, 32)),
          ("MINE", (4, 64))]

SCENES = [
    # The hook shows where the tribe ends up; the film then starts from its first second, and its
    # end runs into the hook's first frame.
    dict(id="hook", shot="lapse", start="last", lead=0.25, tail=0.3, lines=[
        "From first fire to a mine in fifteen simulated minutes."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6")]),
    dict(id="who", shot="lapse", start=0, lead=0.2, tail=0.4, lines=[
        "These are the creatures of Evo, my artificial life lab. Nobody tells them what to build.",
        "One minute forty-one: a lucky try catches, and the tribe has fire."],
        overlays=[dict(k="lower", a=-1, b=2.9), dict(k="ladder", a=-1, b=99, always=True),
                  dict(k="clocks", a=-1, b=99)]),
    dict(id="climb", shot="lapse", start="on", lead=0.4, tail=0.4, lines=[
        "In its light, the others learn it from each other. Then come huts. Fields. Carts.",
        "Kilns, for metal. Engines, which sow the fields for them."],
        overlays=[dict(k="ladder", a=-1, b=99, always=True), dict(k="clocks", a=-1, b=99)]),
    dict(id="mine", shot="lapse", start="on", lead=0.6, tail=0.5, lines=[
        "Fifteen twenty-six on their clock: a mine. Twenty-three seconds on ours.",
        "Fair warning: the order is in the rules. Each craft is a rung, and they can only try the next one. "
        "When they find it is up to them."],
        overlays=[dict(k="ladder", a=-1, b=99, always=True), dict(k="clocks", a=-1, b=99)]),
    dict(id="end", shot="lapse", start="on", lead=0.3, tail=1.4, lines=[
        "So what should they find after the mine?"],
        overlays=[dict(k="ladder", a=-1, b=99, always=True), dict(k="clocks", a=-1, b="L0+0.4"),
                  dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {
    "One minute forty-one: a lucky try catches, and the tribe has fire.":
        "1:41: a lucky try catches, and the tribe has fire.",
    "Fifteen twenty-six on their clock: a mine. Twenty-three seconds on ours.":
        "15:26 on their clock: a mine. 0:23 on ours.",
}

# Times the voice says, checked against the shot's telemetry: (scene, line, what, value).
SAID = [("who", 1, "FIRE", "1:41"), ("mine", 0, "MINE", "15:26")]
OURS = ("mine", 0, "0:23")

CLAIMS = [
    dict(say="nobody tells them what to build; a lucky try catches fire",
         quote=("labs/evo/README.md", "One that does not know fire tries: the try uses the three pieces all the "
                                      "same, and catches one time in twenty.")),
    dict(say="in its light, the others learn it",
         quote=("labs/evo/README.md", "A grazer in the light of a fire of its own tribe learns fire")),
    dict(say="huts, fields, carts, kilns for metal, engines that sow the fields, and mining",
         quote=("labs/evo/README.md", "The crafts are a ladder: fire, building, farming, the wheel, and then "
                                      "smelting, the engine and mining.")),
    dict(say="the order is in the rules: they can only try the next rung",
         quote=("labs/evo/README.md", "a creature can only try the craft after the last it knows, so a tribe climbs "
                                      "the ladder in order")),
    dict(say="the times on both clocks", measure="the shot's telemetry"),
]


def mmss(seconds: float) -> str:
    return f"{int(seconds) // 60}:{int(seconds) % 60:02d}"


def found(c) -> dict:
    """The frame of the shot in which each craft of LADDER first shows (tribe 0)."""
    at = {}
    for d in c.footage("lapse").track:
        for kind, tribe, craft in d["ev"]:
            for name, key in LADDER:
                if (kind, craft) == key and tribe == 0 and name not in at:
                    at[name] = d["f"]
    return at


def check(c, by_id) -> None:
    """Every time the voice says is the telemetry's, and is on screen when the voice says it."""
    track = c.footage("lapse").track
    at = found(c)
    assert list(at) == [name for name, _ in LADDER], f"the ladder shows {list(at)}"
    for scene, line, name, said in SAID:
        frame = at[name]
        assert mmss(track[frame]["tick"] / 60) == said, f"{name} at {mmss(track[frame]['tick'] / 60)}, not {said}"
        s = by_id[scene]
        spoken = s["start"] + round(s["line_starts"][line] * c.FPS)
        assert frame <= spoken, f"{name} shows at frame {frame}, after the voice says it at {spoken}"
    scene, line, said = OURS
    ours = mmss(video_frame(by_id, at["MINE"]) / c.FPS)
    assert ours == said, f"the mine opens at {ours} of ours, not {said}"
    # The mine is in the picture once the voice speaks of it.
    s = by_id["mine"]
    spoken = s["start"] + round(s["line_starts"][0] * c.FPS)
    assert any("mine" in camp for camp in track[spoken]["camps"]), "the mine is not in view"
    # One time-lapse after the hook, every scene on from the one before, so the clocks run on.
    order = sorted(by_id.values(), key=lambda s: s["at"])[1:]
    for a, b in zip(order, order[1:]):
        assert b["start"] == a["start"] + a["frames"], f"{b['id']} does not follow {a['id']}"
    assert order[0]["start"] == 0
    assert by_id["hook"]["start"] + by_id["hook"]["frames"] <= len(c.footage("lapse")), "the hook needs more footage"


def video_frame(by_id, frame: int) -> int:
    """The frame of the video that shows the shot's `frame` (after the hook)."""
    scene = next(s for s in by_id.values() if s["id"] != "hook" and s["start"] <= frame < s["start"] + s["frames"])
    return scene["at"] + frame - scene["start"]


# ---------------------------------------------------------------- drawing of this short


def draw_ladder(draw, img, scene, o, t, alpha, age, d):
    """The rungs of the ladder across the top, each lit with its time when the tribe gets it."""
    import cut
    from edit import ACCENT, FIRE, INK, MUTED, PANEL, font, rgba, spaced
    at = found(cut)
    frame = d["f"]
    track = cut.footage("lapse").track
    x0, y0, w = cut.SAFE_LEFT, 250, cut.SAFE_RIGHT - cut.SAFE_LEFT
    cut.safe((x0, y0 - 60, x0 + w, y0 + 150), "ladder")
    draw.rounded_rectangle((x0, y0 - 60, x0 + w, y0 + 150), 20, fill=rgba(PANEL, 0.86))
    spaced(draw, (x0 + 26, y0 - 26), "TRIBE 0 · THE LADDER", font(28, "Mono"), rgba(ACCENT, 1), 3, "lm")
    step = (w - 40) / len(LADDER)
    for i, (name, _) in enumerate(LADDER):
        cx = x0 + 20 + step * (i + 0.5)
        lit = name in at and at[name] <= frame
        draw.rounded_rectangle((cx - step / 2 + 6, y0 + 10, cx + step / 2 - 6, y0 + 130), 12,
                               fill=rgba(FIRE if lit else PANEL, 0.95 if lit else 0.6),
                               outline=rgba(INK, 0.25), width=2)
        draw.text((cx, y0 + 50), name, font=font(21, "Black", True), fill=rgba(PANEL if lit else MUTED, 1),
                  anchor="mm")
        if lit:
            draw.text((cx, y0 + 95), mmss(track[at[name]]["tick"] / 60), font=font(24, "Mono"),
                      fill=rgba(PANEL, 1), anchor="mm")


def draw_clocks(draw, img, scene, o, t, alpha, age, d):
    """Their clock (simulated) and ours (the video's), side by side above the captions."""
    import cut
    from edit import FIRE, INK, MUTED, PANEL, font, rgba, spaced
    y = 1240
    for i, (label, value, color) in enumerate((("THEIR CLOCK", mmss(d["tick"] / 60), FIRE),
                                                ("OUR CLOCK", mmss((scene["at"] + t * cut.FPS) / cut.FPS), INK))):
        x = cut.SAFE_LEFT + i * 450
        box = (x, y, x + 420, y + 110)
        cut.safe(box, label)
        draw.rounded_rectangle(box, 16, fill=rgba(PANEL, 0.88 * alpha))
        draw.text((x + 24, y + 30), label, font=font(24, "Bold"), fill=rgba(MUTED, alpha), anchor="lm")
        spaced(draw, (x + 24, y + 76), value, font(52, "Mono"), rgba(color, alpha), 2, "lm")


OVERLAYS = dict(ladder=draw_ladder, clocks=draw_clocks)
