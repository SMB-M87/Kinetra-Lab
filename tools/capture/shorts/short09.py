"""Short 09, "Four tribes": the release's open world from minute ten to minute twenty.

One idea: four tribes, each from another school and each school's graduates top of their class,
share one world, and in ten simulated minutes two of them are gone. Which survive depends on the
seed, not on the school. The bars are the census of the telemetry, frame by frame, and every
number and minute the voice says is checked against it.
"""

# The stored open world from its minute ten, the whole world in view: real time for the hook,
# then a time-lapse to minute twenty.
SHOTS = [("world", "1080x1920", "follow=none keep_in=1 zoom=0:11.5 speed=0:1,640:1,670:90,840:90,870:3 frames=1500",
          ["--open-world", "--seconds", "720", "--speed", "1"])]

HOOK = ("FOUR TRIBES, ONE WORLD", "10 MINUTES LATER…")

# Tribe order of the open world and each tribe's color in Evo (as the v0.2.0 video's story.py).
TRIBES = [("MEADOW", "#f27350"), ("MAZE", "#59b3f2"), ("RIFT", "#f2cc4d"), ("OPEN", "#bf80f2")]
TICKS = 60 * 60  # ticks in a simulated minute

BARS = dict(k="bars", a=-1, b=99)

SCENES = [
    dict(id="hook", shot="world", start=0, lead=0.25, tail=0.3, lines=[
        "Four tribes share one world. Ten minutes later, two are gone."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6"), dict(BARS, a="L0+1.4")]),
    dict(id="schools", shot="world", start="on", lead=0.2, tail=0.3, lines=[
        "Each tribe comes from another school of my lab Evo: the meadow, the maze, the rift, and the open world.",
        "And every school's graduates outlived the creatures their line began as.",
        "I saved this world at minute ten, the last moment all four were alive. The maze tribe was down to six."],
        overlays=[dict(k="lower", a=-1, b=2.9), BARS]),
    # A few silent seconds of time-lapse, the bars moving, before the first tribe is gone.
    dict(id="maze", shot="world", start="on", lead=3.0, tail=0.3, lines=[
        "Minute thirteen: the maze tribe is gone."],
        overlays=[BARS]),
    dict(id="meadow", shot="world", start="on", lead=0.9, tail=0.4, lines=[
        "Minute eighteen: the meadow tribe follows. The open world's tribe now holds most of it."],
        overlays=[BARS]),
    dict(id="luck", shot="world", start="on", lead=0.3, tail=0.3, lines=[
        "Were the winners the better school? On twelve seeds, the largest tribe changes with the seed. "
        "Here, luck decided."],
        overlays=[BARS]),
    dict(id="end", shot="world", start="on", lead=0.3, tail=1.4, lines=[
        "So what would let different tribes live side by side?"],
        overlays=[dict(BARS, b="L0+0.4"), dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {
    "Minute thirteen: the maze tribe is gone.": "Minute 13: the maze tribe is gone.",
    "Minute eighteen: the meadow tribe follows. The open world's tribe now holds most of it.":
        "Minute 18: the meadow tribe follows. The open world's tribe now holds most of it.",
}

# What the voice says of the census: (scene, line, tribe, minute it is gone).
GONE = [("maze", 0, 1, 13), ("meadow", 0, 0, 18)]

CLAIMS = [
    dict(say="four tribes from four schools; saved at minute ten, the last moment all four were alive, the maze's 6",
         quote=("labs/evo/README.md", "The first one is the graduates' world after ten simulated minutes, the last "
                                      "moment the seed scan found all four tribes alive: 107 creatures, of the "
                                      "meadow's, the maze's, the rift's and the open world's school 51, 6, 29 and 21")),
    dict(say="every school's graduates outlived the creatures their line began as",
         quote=("labs/evo/README.md", "every graduate outlives the pupil it began as")),
    dict(say="on twelve seeds the largest tribe changes with the seed",
         quote=("labs/evo/findings.md", "on the seeds 1 to 12", "Which school's tribe is the largest differs with the "
                                                                "seed", "their graduates are level, so the seed decides")),
    dict(say="the minutes each tribe is gone, two gone at minute twenty, the open world's the largest",
         measure="the shot's telemetry"),
]


def check(c, by_id) -> None:
    track = c.footage("world").track
    assert track[0]["tribes"] == [51, 6, 29, 21] and track[0]["tick"] == 10 * TICKS, "not the stored minute ten"
    for scene, line, tribe, minute in GONE:
        gone = next(d for d in track if d["tribes"][tribe] == 0)
        assert gone["tick"] // TICKS == minute, f"tribe {tribe} gone in minute {gone['tick'] / TICKS:.2f}, not {minute}"
        s = by_id[scene]
        assert gone["f"] <= s["start"] + round(s["line_starts"][line] * c.FPS), f"tribe {tribe} still on screen"
        assert all(d["tribes"][tribe] == 0 for d in track[gone["f"]:]), f"tribe {tribe} comes back"
    twenty = next(d for d in track if d["tick"] >= 20 * TICKS)
    alive = [n for n in twenty["tribes"] if n]
    assert len(alive) == 2 and max(twenty["tribes"]) == twenty["tribes"][3], f"minute 20: {twenty['tribes']}"
    # While the voice speaks of minute ten, the picture is in it.
    s = by_id["schools"]
    said = track[s["start"] + round(s["line_starts"][2] * c.FPS) + 60]
    assert said["tick"] < 11 * TICKS, f"the voice speaks of minute ten at {said['tick'] / TICKS:.1f}"
    s = by_id["meadow"]
    at = s["start"] + round(s["line_starts"][0] * c.FPS)
    assert max(track[at]["tribes"]) == track[at]["tribes"][3], "the open world's tribe is not the largest"
    # One take: every scene goes on where the one before ended, so the census runs on.
    order = sorted(by_id.values(), key=lambda s: s["at"])
    for a, b in zip(order, order[1:]):
        assert b["start"] == a["start"] + a["frames"], f"{b['id']} does not follow {a['id']}"
    assert order[-1]["start"] + order[-1]["frames"] <= len(track), "the shot is too short"


def measure_text(c) -> str:
    """The census at minute twenty, for the texts to post."""
    twenty = next(d for d in c.footage("world").track if d["tick"] >= 20 * TICKS)
    return f"{twenty['pop']} grazers: {twenty['tribes']}"


# ---------------------------------------------------------------- drawing of this short


def draw_bars(draw, img, scene, o, t, alpha, age, d):
    """The census per tribe, from this frame's telemetry, with the simulated minute."""
    import cut
    from edit import INK, MUTED, PANEL, font, rgba, spaced
    if alpha <= 0:
        return
    x0, y0, w, h = cut.SAFE_LEFT, 980, cut.SAFE_RIGHT - cut.SAFE_LEFT, 360
    cut.safe((x0, y0, x0 + w, y0 + h), "bars")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 22, fill=rgba(PANEL, 0.9 * alpha))
    minute = d["tick"] / TICKS
    spaced(draw, (x0 + 30, y0 + 42), f"MINUTE {int(minute)}", font(34, "Black", True), rgba(INK, alpha), 3, "lm")
    draw.text((x0 + w - 30, y0 + 42), f"{d['pop']} GRAZERS", font=font(30, "Mono"), fill=rgba(MUTED, alpha),
              anchor="rm")
    top = 110
    for i, ((name, color), n) in enumerate(zip(TRIBES, d["tribes"])):
        y = y0 + 90 + i * 66
        rgb = tuple(int(color[k:k + 2], 16) for k in (1, 3, 5))
        draw.text((x0 + 30, y + 24), name, font=font(28, "Black", True), fill=rgba(INK if n else MUTED, alpha),
                  anchor="lm")
        bar = (w - 360) * min(n, top) / top
        if n:
            draw.rounded_rectangle((x0 + 200, y + 6, x0 + 200 + max(bar, 8), y + 42), 8, fill=rgba(rgb, alpha))
        draw.text((x0 + 220 + bar, y + 24), str(n) if n else "GONE", font=font(30, "Black", True),
                  fill=rgba(rgb if n else MUTED, alpha), anchor="lm")


OVERLAYS = dict(bars=draw_bars)
