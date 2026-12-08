"""Short 01, "They learned to eat from a crowd simulation": what is filmed, said, shown and checked.

One idea: a brain that learned to walk to a goal from Demo's crowd agents, which never saw food,
eats when food takes the goal's place. The proof is Evo's own: the founder of `--unschooled` on a
seed is the very random brain that `--school demo` sends to school on that seed (founders.cpp
draws it first from the seed's stream), so the two meadows of one seed differ only by school.

The measurement runs before the edit (`MEASURE`): food eaten in the first 30 simulated seconds,
seeds 1 to 8, before and after school. The film shows the seed with the largest gain, and says so.
"""
# The seeds of the measurement, and how long each meadow runs.
SEEDS = range(1, 9)
SECONDS = 30
# The seed the film shows: the one where school gains most (checked against the measurement).
SEED = 5

# Each shot: name, window size, the director's spec, and kinetra_evo's arguments.
SHOTS = [
    # A grazer close, at the start of the schooled meadow; the hook, the swap and the end use it.
    ("pupil", "1080x1920", "follow=grazer at=0,0 keep_in=1 zoom=0:66,900:58 smooth=2.5 frames=960",
     ["--seed", str(SEED), "--school", "demo", "--seconds", "40", "--speed", "1"]),
    # The same meadow twice, whole, for the first 30 simulated seconds at six times real time.
    ("before", "1080x780", "follow=none keep_in=1 zoom=0:16.6 speed=0:6 frames=151",
     ["--seed", str(SEED), "--unschooled", "--seconds", "40", "--speed", "1"]),
    ("after", "1080x780", "follow=none keep_in=1 zoom=0:16.6 speed=0:6 frames=151",
     ["--seed", str(SEED), "--school", "demo", "--seconds", "40", "--speed", "1"]),
]

# The frame of the pupil shot that opens the short and that the end returns to, so it loops.
LOOP_FRAME = 300

HOOK = ("THEY LEARNED TO EAT", "FROM A CROWD SIMULATION")

SCENES = [
    dict(id="hook", shot="pupil", start=LOOP_FRAME, lead=0.25, tail=0.2, lines=[
        "I taught these creatures to eat. Their teacher was a crowd simulation.",
        "One that has never seen a single piece of food."],
        overlays=[dict(k="hook", a=-1.0, b="L1+1.2"),  # full from the first frame
                  dict(k="lower", a="L1", b="L1+3.4")]),
    dict(id="teacher", card="teacher", bg=("pupil", 520), lead=0.35, tail=0.3, lines=[
        "In my lab Demo, agents cross a square. Each walks to its goal without bumping into the others.",
        "Every brain watched them sixty thousand times, and learned to copy their next move. Tough school."],
        overlays=[]),
    dict(id="swap", shot="pupil", start=LOOP_FRAME + 210, lead=0.3, tail=0.4, lines=[
        "Then I moved the pupils into a meadow. Food takes the place of the goal."],
        overlays=[dict(k="goal", a="L0+2.2", b=99), dict(k="tag", text="THE PUPIL", sub="schooled by Demo's crowd",
                                                         a=0.2, b="L0+2.0")]),
    dict(id="proof", stack=("before", "after"), hold_tick=SECONDS * 60, push="L1", lead=0.35, tail=0.6,
         sync=(1, 0.9), panels=[
             dict(title="BEFORE SCHOOL", sub="a random brain", color="RED", count=lambda d: d["t"]["eaten"],
                  unit="FOOD EATEN"),
             dict(title="AFTER SCHOOL", sub="the same brain, taught by the crowd", color="ACCENT",
                  count=lambda d: d["t"]["eaten"], unit="FOOD EATEN")], lines=[
        "Same brain, same meadow. On top, before school. Below, after.",
        "Thirty seconds in: fourteen pieces of food, against five hundred and forty-four.",
        "Fair warning: I picked my best seed. Over eight seeds, school won five, and lost three."],
        overlays=[dict(k="seeds", a="L2+2.6", b=99)]),
    dict(id="end", shot="pupil", start="loop", lead=0.3, tail=1.4, lines=[
        "So if you could pick their next teacher, what would it be?"],
        overlays=[dict(k="end", a="L0+0.4", b=99), dict(k="hook", a="end-0.5", b=99)]),
]

# Captions that write the spoken numbers as digits.
CAPTIONS = {
    "Every brain watched them sixty thousand times, and learned to copy their next move. Tough school.":
        "Every brain watched them 60,000 times, and learned to copy their next move. Tough school.",
    "Thirty seconds in: fourteen pieces of food, against five hundred and forty-four.":
        "30 seconds in: 14 pieces of food, against 544.",
    "Fair warning: I picked my best seed. Over eight seeds, school won five, and lost three.":
        "Fair warning: I picked my best seed. Over 8 seeds, school won 5, and lost 3.",
}

# What the voice claims, and where each claim is checked before the edit renders.
#   quote: the text must appear in the file, so a changed finding stops the render;
#   measure: the measurement of this run must say it.
CLAIMS = [
    dict(say="Demo's agents walk to a goal past each other, and never saw food",
         quote=("labs/evo/findings.md", "The agents never saw food: they learned to head for their waypoint past "
                                        "each other, and food takes the waypoint's place.")),
    dict(say="sixty thousand lessons, each a copy of the next move",
         quote=("labs/evo/README.md", "`teach()` then shows a brain 60,000 lessons drawn at random")),
    dict(say="food takes the place of the goal",
         quote=("labs/evo/README.md", "That one sense means all three is what turns a lesson in walking a route "
                                      "into a skill in finding food")),
    dict(say="same brain before and after school",
         quote=("labs/evo/src/school/founders.cpp", "auto brain = Brain::random(random, schooling.initial_scale);",
                "founders.push_back({Brain::random(random, Schooling{}.initial_scale), 0});")),
    dict(say="fourteen against five hundred and forty-four, at thirty seconds, on the seed shown",
         measure="seed_numbers"),
    dict(say="the best seed; school won five of eight and lost three", measure="tally"),
]


def measure(shoot, evo) -> dict:
    """Food eaten in SECONDS on each seed, by the same random brain before and after Demo's school."""
    result = dict(seconds=SECONDS, before={}, after={})
    for seed in SEEDS:
        result["before"][str(seed)] = shoot.eaten(evo, ["--seed", str(seed), "--unschooled"], SECONDS)
        result["after"][str(seed)] = shoot.eaten(evo, ["--seed", str(seed), "--school", "demo"], SECONDS)
    return result


def check(c, by_id) -> None:
    """The measurement says what the voice says, and the footage shows it when the voice says it."""
    m = c.measurement()
    check_measurement(m)
    # The meadows on screen are the measured ones: the same food eaten at 30 simulated seconds.
    ticks = SECONDS * 60
    proof = by_id["proof"]
    line, offset = proof["sync"]
    at = round((proof["line_starts"][line] + offset) * c.FPS)
    for name in proof["stack"]:
        measured = m[name][str(SEED)]
        d = next(d for d in c.footage(name).track if d["tick"] >= ticks)
        assert d["tick"] == ticks, f"{name}: no frame at tick {ticks}"
        assert d["t"]["eaten"] == measured, f"{name}: {d['t']['eaten']} eaten on screen, {measured} measured"
        # When the voice says "thirty seconds in", both meadows show the thirtieth second, and hold it.
        shown = c.footage(name).telemetry(min(at, c.stack_hold(proof, name)))
        assert shown["tick"] == ticks, f"{name} is not at {SECONDS} s when the voice says so"
        assert shown["t"]["eaten"] == measured, f"{name} shows another number"
        last = c.footage(name).telemetry(min(proof["frames"], c.stack_hold(proof, name)))
        assert last == shown, f"{name} moves on after the voice said its number"
    # The swap shows the pupil's goal while the label says it is food.
    swap = by_id["swap"]
    a = round(c.resolve(swap["overlays"][0]["a"], swap) * c.FPS)
    shown = [c.footage("pupil").telemetry(swap["start"] + k) for k in range(a, swap["frames"])]
    with_goal = sum(1 for d in shown if d.get("sub", {}).get("goal"))
    assert with_goal >= 0.9 * len(shown), f"the pupil has a goal in only {with_goal} of {len(shown)} frames"
    # The hook and the end follow a living grazer.
    for scene in (by_id["hook"], by_id["end"]):
        assert c.subject_lives(scene), f"{scene['id']}: the subject is lost"


def check_measurement(m: dict) -> None:
    """The spoken numbers against the measurement (eaten in 30 s per seed, before and after)."""
    gain = {s: m["after"][s] - m["before"][s] for s in m["after"]}
    assert max(gain, key=gain.get) == str(SEED), f"the best seed is {max(gain, key=gain.get)}, not {SEED}"
    assert (m["before"][str(SEED)], m["after"][str(SEED)]) == (14, 544), (m["before"][str(SEED)], m["after"][str(SEED)])
    won = sum(1 for s in gain if gain[s] > 0)
    lost = sum(1 for s in gain if gain[s] < 0)
    assert (won, lost) == (5, 3), f"school won {won} and lost {lost} of eight"


# ---------------------------------------------------------------- drawing of this short


# The drawing imports the edit when it runs, so that shoot.py and voice.py read this script without it.


def draw_seeds(draw, img, scene, o, t, alpha, age, d):
    """The tally of the eight seeds: a dot per seed, green where school gained, red where it lost."""
    import cut
    from edit import ACCENT, INK, PANEL, RED, ease, font, rgba, spaced
    if alpha <= 0:
        return
    m = cut.measurement()
    x0, y0, w, h = cut.SAFE_LEFT, 690, cut.SAFE_RIGHT - cut.SAFE_LEFT, 250
    cut.safe((x0, y0, x0 + w, y0 + h), "seed tally")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 20, fill=rgba(PANEL, 0.92 * alpha), outline=rgba(INK, 0.4 * alpha),
                           width=2)
    spaced(draw, (x0 + 30, y0 + 44), "8 SEEDS · 30 S EACH", font(30, "Mono"), rgba(ACCENT, alpha), 2, "lm")
    seeds = sorted(m["after"], key=int)
    step = (w - 60) / len(seeds)
    for i, s in enumerate(seeds):
        gain = m["after"][s] - m["before"][s]
        on = ease((age - i * 0.12) / 0.25) * alpha
        cx, cy = x0 + 30 + step * (i + 0.5), y0 + 130
        color = ACCENT if gain > 0 else RED
        draw.ellipse((cx - 30, cy - 30, cx + 30, cy + 30), fill=rgba(color, on))
        draw.text((cx, cy), s, font=font(30, "Black", True), fill=rgba(PANEL, on), anchor="mm")
        draw.text((cx, cy + 60), f"{gain:+d}", font=font(22, "Bold"), fill=rgba(INK, on), anchor="mm")
    won = sum(1 for s in seeds if m["after"][s] > m["before"][s])
    draw.text((x0 + w - 30, y0 + 44), f"SCHOOL WON {won} OF {len(seeds)}", font=font(30, "Black", True),
              fill=rgba(INK, alpha * ease((age - 1.2) / 0.3)), anchor="rm")


def card_teacher(scene, t):
    """Demo's crowd at the Crossing, from its clip in docs/media, as the teacher."""
    import cut
    from PIL import Image, ImageDraw
    from edit import ACCENT, FIRE, INK, ease, font, rgba, spaced, window
    img = cut.blurred(*scene["bg"]).copy().convert("RGBA")
    draw = ImageDraw.Draw(img)
    say = scene["line_starts"]
    a = ease(t / 0.35)
    left = cut.SAFE_LEFT
    spaced(draw, (left, 250), "THE TEACHER", font(40, "Mono"), rgba(ACCENT, a), 6, "lm")
    spaced(draw, (left, 340), "DEMO'S CROWD", font(100, "Black", True), rgba(INK, a), 3, "lm")
    draw.text((left, 420), "a crowd simulation: no food anywhere", font=font(36, "Medium"), fill=rgba(cut.MUTED, a),
              anchor="lm")
    # The Crossing clip, cropped to the square where the streams cross.
    frame = cut.base.gif_frame("demo-crossing-clip", t).crop((250, 20, 890, 500))
    pw = cut.W - 2 * 40
    ph = round(pw * frame.height / frame.width)
    panel = frame.resize((pw, ph), Image.LANCZOS)
    y = 480 + (1 - a) * 40
    mask = Image.new("L", (pw, ph), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, pw, ph), 22, fill=int(255 * a))
    img.paste(panel.convert("RGBA"), (40, int(y)), mask)
    draw.rounded_rectangle((40, y, 40 + pw, y + ph), 22, outline=rgba(ACCENT, a), width=4)
    goal = window(t, say[0] + 2.2, say[1])
    if goal:
        # The routes end in their waypoints: dots at the clip's right edge (803, 227 to 312),
        # fixed for the whole scenario.
        sx = pw / frame.width
        for gx, gy in ((803, 227), (803, 270), (803, 312)):
            cut.ring(draw, (40 + (gx - 250) * sx, y + (gy - 20) * sx), 26, FIRE, goal, 5)
        cut.tag(draw, 330, y + ph - 160, "GOAL", "where each agent walks", goal, FIRE)
    lessons = window(t, say[1], 1e9)
    if lessons:
        cut.tag(draw, left + 20, y + 30, "60,000 LESSONS", "copy the teacher's next move", lessons)
    return img


OVERLAYS = dict(seeds=draw_seeds)
CARDS = dict(teacher=card_teacher)
