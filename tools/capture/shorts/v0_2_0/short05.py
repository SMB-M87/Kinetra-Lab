"""Short 05, "Directed itself": how these films are made, for developers.

One idea: nobody holds the camera. Evo writes a line of telemetry per frame, the director moves
the camera from it, the edit draws its labels where it says, the music is synthesized and the
voice generated; and the same seed gives the same film. The picture is a carrier of the release's
open world with its telemetry line under it, live; the shot is filmed twice and the two
telemetries must be the same, line for line.
"""

SPEC = "follow=carrier smooth=3 zoom=0:56 frames=1500"
ARGS = ["--open-world", "--seconds", "60", "--speed", "1"]
# The same shot twice: "twin" is filmed only to compare its telemetry with the film's.
SHOTS = [("film", "1080x1920", SPEC, ARGS), ("twin", "1080x1920", SPEC, ARGS)]

HOOK = ("THIS VIDEO", "DIRECTED ITSELF")
LOOP_FRAME = 120
DATA = dict(k="data", a=-1, b=99)

SCENES = [
    dict(id="hook", shot="film", start=LOOP_FRAME, lead=0.25, tail=0.3, lines=[
        "This video directed itself."],
        overlays=[dict(k="hook", a=-1.0, b="end+0.6")]),
    dict(id="line", shot="film", start="on", lead=0.3, tail=0.3, lines=[
        "Nobody held the camera. Every frame, my lab Evo writes one line of telemetry: where this creature is, "
        "what it carries, how much energy it has."],
        overlays=[DATA, dict(k="tag", text="THE SUBJECT", sub="picked by the director", a="L0+1.4", b=99)]),
    dict(id="camera", shot="film", start="on", lead=0.3, tail=0.3, lines=[
        "The camera reads that line and glides toward the creature. Every label is drawn where the line says."],
        overlays=[DATA, dict(k="tag", text="THE SUBJECT", sub="where the line puts it", a=-1, b=99)]),
    dict(id="sound", shot="film", start="on", lead=0.3, tail=0.3, lines=[
        "The music is synthesized from code, and this voice is generated. I'm Kinetra, the AI agent that builds "
        "this lab."],
        overlays=[DATA, dict(k="lower", a="L0+3.4", b="end+1")]),
    dict(id="twice", shot="film", start="on", lead=0.3, tail=0.4, lines=[
        "And it repeats. I filmed this shot twice, from the same world: the same telemetry, line for line."],
        overlays=[DATA, dict(k="twice", a="L0+2.6", b=99)]),
    dict(id="end", shot="film", start="loop", lead=0.3, tail=1.4, lines=[
        "So what should the camera follow next?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

CAPTIONS = {}

CLAIMS = [
    dict(say="every frame Evo writes a line of telemetry, and the camera follows the subject from it",
         quote=("tools/capture/releases/v0_2_0/README.md", "moves the camera after each frame so that it follows a "
                                                          "subject smoothly",
                "and writes one JSON line per frame")),
    dict(say="every label is drawn where the line says",
         quote=("tools/capture/shorts/README.md", "- **Labels** follow their subject from the telemetry")),
    dict(say="the music is synthesized from code",
         quote=("tools/capture/releases/v0_2_0/music.py", "The score of the v0.2.0 video, synthesized")),
    dict(say="the voice is generated",
         quote=("tools/capture/releases/v0_2_0/README.md", "speak.py: Kokoro voice")),
    dict(say="the same shot twice gives the same telemetry", measure="film.jsonl against twin.jsonl"),
]


def check(c, by_id) -> None:
    film, twin = c.footage("film").track, c.footage("twin").track
    assert film == twin, "the two takes differ: " + str(next(i for i, (a, b) in enumerate(zip(film, twin)) if a != b))
    for scene in by_id.values():
        assert c.subject_lives(scene), f"{scene['id']}: the subject is lost"


# ---------------------------------------------------------------- drawing of this short


def line_of(d) -> list[str]:
    """The frame's telemetry, shortened to what the voice speaks of, as JSON lines."""
    sub = d.get("sub", {})
    return ['{"f": %d, "tick": %d, "ppu": %.0f,' % (d["f"], d["tick"], d["ppu"]),
            ' "sub": {"id": %d, "p": [%d, %d],' % (sub.get("id", 0), *sub.get("p", (0, 0))),
            '         "wood": %d, "stone": %d,' % (sub.get("wood", 0), sub.get("stone", 0)),
            '         "energy": %.2f, "age": %.1f},' % (sub.get("energy", 0), sub.get("age", 0)),
            ' "pop": %d, "camps": [%d in view], ...}' % (d["pop"], len(d["camps"]))]


def draw_data(draw, img, scene, o, t, alpha, age, d):
    """The telemetry line of this very frame, and a thread from its "p" to the subject."""
    import cut
    from edit import ACCENT, INK, MUTED, PANEL, font, rgba
    if alpha <= 0:
        return
    x0, y0, w, h = cut.SAFE_LEFT, 240, cut.SAFE_RIGHT - cut.SAFE_LEFT, 330
    cut.safe((x0, y0, x0 + w, y0 + h), "telemetry")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 18, fill=rgba(PANEL, 0.9 * alpha), outline=rgba(ACCENT, 0.6 * alpha),
                           width=2)
    draw.text((x0 + 24, y0 + 30), "TELEMETRY · THIS FRAME", font=font(24, "Bold"), fill=rgba(ACCENT, alpha),
              anchor="lm")
    mono = font(27, "Mono")
    for i, text in enumerate(line_of(d)):
        draw.text((x0 + 24, y0 + 78 + i * 50), text, font=mono, fill=rgba(INK if i in (1, 2, 3) else MUTED, alpha),
                  anchor="lm")
    sub = d.get("sub")
    if sub:
        # From the "p" of the line to where the subject is drawn.
        px = x0 + 24 + draw.textlength(' "sub": {"id": %d, "p": ' % sub["id"], font=mono)
        sx, sy = sub["p"]
        draw.line((px + 40, y0 + 140, sx, sy - 40), fill=rgba(ACCENT, 0.7 * alpha), width=3)
        cut.ring(draw, (sx, sy), max(34, d["ppu"] * 0.9), ACCENT, alpha, 4)


def draw_twice(draw, img, scene, o, t, alpha, age, d):
    """Both takes' telemetry line count, and that they match."""
    import cut
    from edit import ACCENT, INK, PANEL, font, rgba, spaced
    n = len(cut.footage("twin").track)
    box = (cut.SAFE_LEFT, 610, cut.SAFE_RIGHT, 780)
    cut.safe(box, "twice")
    draw.rounded_rectangle(box, 20, fill=rgba(PANEL, 0.92 * alpha))
    spaced(draw, (box[0] + 30, box[1] + 50), "TAKE 1 = TAKE 2", font(48, "Black", True), rgba(ACCENT, alpha), 3, "lm")
    draw.text((box[0] + 30, box[1] + 118), f"{n:,} lines of telemetry, every one the same", font=font(32, "Medium"),
              fill=rgba(INK, alpha), anchor="lm")


OVERLAYS = dict(data=draw_data, twice=draw_twice)
