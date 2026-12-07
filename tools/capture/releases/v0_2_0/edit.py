"""Edits the v0.2.0 video from the footage of shoot.sh, the voice of speak.py and story.py.

It lays the scenes out on a timeline that the spoken lines set, draws the motion graphics
over each frame (labels that follow a creature or a camp, chapter cards, the title, charts and
the end card), mixes the voice with music.py's score, and writes the video with its chapters,
its transcript, its subtitles, its title and its description into KINETRA_FILM_OUTPUT.

Usage: edit.py [--preview SCENE...] [--every N]
  --preview  render only these scenes, into preview.mp4 in the work directory
  --every    render only every Nth frame (a quick look at the timing)
"""
from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import wave
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import music
from speak import line_path
from story import CHAPTERS_FOR_LIST, DESCRIPTION_INTRO, DESCRIPTION_NOTES, LADDER, SCENES, TITLE, TRIBES

W, H, FPS = 1920, 1080, 30
WORK = Path(os.environ["KINETRA_FILM_WORK"])
OUTPUT = Path(os.environ.get("KINETRA_FILM_OUTPUT", WORK / "export"))
HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
MEDIA = REPO / "docs" / "media"

INK = (245, 243, 234)
MUTED = (160, 178, 174)
ACCENT = (184, 224, 106)
FIRE = (255, 179, 71)
PANEL = (10, 17, 20)
RED = (240, 110, 90)

GAP = 0.35  # silence between two lines of a scene
FADE = 10  # frames of crossfade between scenes
INTRO = 1.6  # seconds a chapter card stays

FONT_DIR = Path("/usr/share/fonts/opentype/inter")
MONO = Path("/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Bold.ttf")


@lru_cache(maxsize=None)
def font(size: int, weight: str = "SemiBold", display: bool = False) -> ImageFont.FreeTypeFont:
    if weight == "Mono":
        return ImageFont.truetype(str(MONO), size)
    name = ("InterDisplay-" if display else "Inter-") + weight + ".otf"
    return ImageFont.truetype(str(FONT_DIR / name), size)


# ---------------------------------------------------------------- easing and text


def clamp(x: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return max(lo, min(hi, x))


def ease(x: float) -> float:
    x = clamp(x)
    return 1 - (1 - x) ** 3


def smooth(x: float) -> float:
    x = clamp(x)
    return x * x * (3 - 2 * x)


def window(t: float, a: float, b: float, fade: float = 0.35) -> float:
    """Opacity of something shown from a to b: it fades in and out."""
    if t < a or t > b:
        return 0.0
    return min(ease((t - a) / fade), ease((b - t) / fade) if b < 1e8 else 1.0)


def rgba(color, alpha: float):
    return (*color[:3], int(255 * clamp(alpha)))


def spaced(draw: ImageDraw.ImageDraw, xy, text: str, fnt, fill, tracking: float = 0.0, anchor: str = "la"):
    """Text with letter spacing; anchor l/m/r on x, a/m/s on y as Pillow's."""
    widths = [draw.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + tracking * max(0, len(text) - 1)
    x, y = xy
    if anchor[0] == "m":
        x -= total / 2
    elif anchor[0] == "r":
        x -= total
    for ch, w in zip(text, widths):
        draw.text((x, y), ch, font=fnt, fill=fill, anchor="l" + anchor[1])
        x += w + tracking
    return total


def text_width(text: str, fnt, tracking: float = 0.0) -> float:
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    return sum(probe.textlength(ch, font=fnt) for ch in text) + tracking * max(0, len(text) - 1)


def pill(draw, x, y, text, alpha, color=ACCENT, size=30, side=1, sub=None):
    """A label: a dark rounded box with a colored edge; (x, y) is the end of its leader line."""
    fnt = font(size, "Bold")
    w = text_width(text, fnt, 1.5) + 36
    h = size + 26
    if sub:
        w = max(w, text_width(sub, font(20, "Medium")) + 36)
        h += 28
    x0 = x if side > 0 else x - w
    y0 = y - h / 2
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 10, fill=rgba(PANEL, 0.82 * alpha))
    draw.rounded_rectangle((x0, y0, x0 + 6, y0 + h), 3, fill=rgba(color, alpha))
    spaced(draw, (x0 + 20, y0 + 13 + size * 0.5), text, fnt, rgba(INK, alpha), 1.5, "lm")
    if sub:
        draw.text((x0 + 20, y0 + size + 22), sub, font=font(20, "Medium"), fill=rgba(MUTED, alpha), anchor="lm")
    return w, h


def callout(draw, p, text, alpha, color=ACCENT, radius=26, direction=(1, -1), pulse=0.0, sub=None, ring=True,
            reach_px=70):
    """A ring around a point on screen, a leader line and a label."""
    if alpha <= 0 or p is None:
        return
    x, y = p
    r = radius * (1 + 0.06 * math.sin(pulse * 6))
    if ring:
        draw.ellipse((x - r, y - r, x + r, y + r), outline=rgba(color, alpha), width=4)
    dx, dy = direction
    # Keep the label on screen: it needs its own width beyond the leader line.
    need = r + 140 + text_width(text, font(30, "Bold"), 1.5) + 60
    if dx > 0 and x + need > W - 30:
        dx = -1
    elif dx < 0 and x - need < 30:
        dx = 1
    if y + dy * 120 < 110:
        dy = 1
    if y + dy * 120 > H - 120:
        dy = -1
    reach = ease(alpha)
    sx, sy = x + dx * r * 0.72, y + dy * r * 0.72
    ex, ey = sx + dx * reach_px * reach, sy + dy * reach_px * reach
    draw.line((sx, sy, ex, ey), fill=rgba(color, alpha), width=3)
    hx = ex + dx * 50 * reach
    draw.line((ex, ey, hx, ey), fill=rgba(color, alpha), width=3)
    pill(draw, hx + dx * 4, ey, text, alpha, color, side=dx, sub=sub)


# ---------------------------------------------------------------- footage


class Shot:
    def __init__(self, name: str):
        self.name = name
        self.path = WORK / f"{name}.mp4"
        self.track = [json.loads(line) for line in (WORK / f"{name}.jsonl").read_text().splitlines()]

    def __len__(self):
        return len(self.track)

    def telemetry(self, frame: int) -> dict:
        return self.track[max(0, min(frame, len(self.track) - 1))]

    def first(self, test) -> int:
        for i, d in enumerate(self.track):
            if test(d):
                return i
        raise ValueError(f"{self.name}: the event was not filmed")

    def fire_frame(self) -> int:
        """The frame the camp the shot follows starts to burn."""
        start = self.track[0]["camps"]
        followed = [c["i"] for c in start if c["p"] == [960, 540]] or [c["i"] for c in start]
        return self.first(lambda d: any(c["i"] in followed and c["fire"] for c in d["camps"]))

    def frames(self, start: int, count: int):
        """Decoded frames from `start`, as many as `count`; the last frame repeats past the end."""
        cmd = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-i", str(self.path), "-vf",
               f"select=gte(n\\,{start})", "-vsync", "0", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        size = W * H * 3
        last = None
        for _ in range(count):
            data = proc.stdout.read(size) if proc.poll() is None or last is None else b""
            if len(data) == size:
                last = Image.frombuffer("RGB", (W, H), data, "raw", "RGB", 0, 1).copy()
            yield last
        proc.stdout.close()
        proc.kill()
        proc.wait()

    def still(self, frame: int) -> Image.Image:
        return next(self.frames(frame, 1))


@lru_cache(maxsize=None)
def shot(name: str) -> Shot:
    return Shot(name)


@lru_cache(maxsize=None)
def blurred(name: str, frame: int) -> Image.Image:
    small = shot(name).still(frame).resize((W // 6, H // 6), Image.BILINEAR)
    small = small.filter(ImageFilter.GaussianBlur(6))
    big = small.resize((W, H), Image.BICUBIC)
    return Image.blend(big, Image.new("RGB", (W, H), (6, 10, 12)), 0.55)


@lru_cache(maxsize=None)
def vignette() -> Image.Image:
    y, x = np.mgrid[0:H, 0:W]
    d = np.sqrt(((x - W / 2) / (W / 2)) ** 2 + ((y - H / 2) / (H / 2)) ** 2)
    a = np.clip((d - 0.65) / 0.75, 0, 1) ** 1.6 * 150
    layer = np.zeros((H, W, 4), np.uint8)
    layer[..., 3] = a.astype(np.uint8)
    return Image.fromarray(layer, "RGBA")


# ---------------------------------------------------------------- timeline


def wav_seconds(path: Path) -> float:
    with wave.open(str(path)) as f:
        return f.getnframes() / f.getframerate()


def resolve(value, scene) -> float:
    """A time in a scene: seconds, 'fire', 'L2' (the start of line 2), with an optional +offset."""
    if isinstance(value, (int, float)):
        return float(value)
    base, _, offset = value.partition("+")
    extra = float(offset) if offset else 0.0
    if base == "fire":
        return (scene["fire"] - scene["start"]) / FPS + extra
    if base.startswith("L"):
        return scene["line_starts"][int(base[1:])] + extra
    raise ValueError(value)


def layout() -> list[dict]:
    t = 0.0
    out = []
    previous = None
    for raw in SCENES:
        scene = dict(raw)
        lead = scene.get("lead", 0.45 if scene.get("shot") else 0.7)
        starts, cursor = [], lead
        for text in scene["lines"]:
            starts.append(cursor)
            cursor += wav_seconds(line_path(text)) + GAP
        scene["line_starts"] = starts
        scene["seconds"] = max(cursor - (GAP if starts else 0) + scene.get("tail", 0.5), scene.get("min", 0))
        scene["frames"] = round(scene["seconds"] * FPS)
        if scene.get("shot"):
            s = shot(scene["shot"])
            if scene.get("sync"):
                index, event, offset = scene["sync"]
                scene["fire"] = s.fire_frame()
                scene["start"] = max(0, scene["fire"] - round((starts[index] + offset) * FPS))
            elif scene.get("start", 0) == -1:
                scene["start"] = previous["start"] + previous["frames"]
            if scene.get("fire") is None:
                try:
                    scene["fire"] = s.fire_frame()
                except ValueError:
                    scene["fire"] = 0
            spare = len(s) - scene["start"] - scene["frames"]
            if spare < 0:
                print(f"edit: {scene['id']} needs {-spare} frames more of {scene['shot']}; its last frame holds")
        scene["at"] = round(t * FPS)
        t += scene["frames"] / FPS
        out.append(scene)
        previous = scene
    return out


# ---------------------------------------------------------------- overlays on footage


def nearest_camp(d: dict, part: str):
    best, best_d = None, 1e9
    for c in d["camps"]:
        key = "p" if part in ("fire", "pile", "camp") else part
        if key not in c or (part == "fire" and not c["fire"]):
            continue
        x, y = c[key]
        e = (x - W / 2) ** 2 + (y - H / 2) ** 2
        if e < best_d:
            best, best_d = c, e
    return best


CRAFTS = ["FIRE", "HUTS", "FIELDS", "CARTS", "KILNS", "ENGINES", "MINES"]
DIRECTIONS = {"fire": (1, -1), "pile": (-1, 1), "mine": (-1, 1), "kiln": (1, -1), "hut": (-1, -1),
              "field": (1, 1), "camp": (1, -1)}


def carry_text(sub: dict, recent: list[dict]) -> tuple[str, str | None]:
    wood, stone = sub["wood"], sub["stone"]
    if not (wood or stone) and any(r.get("sub", {}).get("id") == sub["id"] and r["sub"]["wood"] + r["sub"]["stone"]
                                   for r in recent):
        return "DELIVERED", "the camp's pile grows"
    if wood or stone:
        parts = ([f"{wood} WOOD"] if wood else []) + ([f"{stone} STONE"] if stone else [])
        return "CARRYING " + " + ".join(parts), "to its tribe's camp"
    return "LOOKING FOR WOOD AND STONE", None


def draw_overlays(draw, layer, scene, t, d, local, recent=()):
    for o in scene["overlays"]:
        a = resolve(o.get("a", 0), scene)
        b = resolve(o.get("b", 1e9), scene) if o.get("b") is not None else 1e9
        if "dur" in o:
            b = a + o["dur"]
        k = o["k"]
        alpha = window(t, a, b)
        if alpha <= 0 and k not in ("bars", "ladder"):
            continue
        if k == "sub" and d.get("sub"):
            sub = d["sub"]
            radius = max(24, d["ppu"] * 0.95)
            text, note = o["text"], None
            if text == "@carry":
                text, note = carry_text(sub, list(recent))
            if text == "@skills":
                draw_skills(draw, sub, alpha, t - a)
                continue
            callout(draw, sub["p"], text, alpha, radius=radius, pulse=t, sub=note)
        elif k == "camp":
            part = o["part"]
            camp = nearest_camp(d, part)
            if not camp:
                continue
            key = "p" if part in ("fire", "pile", "camp") else part
            text = o["text"]
            if text == "@pile":
                text = f"CAMP PILE: {camp['wood']} WOOD, {camp['stone']} STONE"
            color = FIRE if part == "fire" else ACCENT
            radius = d["ppu"] * (2.2 if part in ("fire", "pile") else 1.4)
            direction = DIRECTIONS[part]
            if key != "p":
                # A part of a camp points its label away from the camp's center, so labels never cross.
                ox, oy = camp[key][0] - camp["p"][0], camp[key][1] - camp["p"][1]
                direction = (1 if ox >= 0 else -1, 1 if oy > 0 else -1)
            callout(draw, camp[key], text, alpha, color=color, radius=max(22, radius),
                    direction=tuple(o.get("dir", direction)), pulse=t, reach_px=o.get("reach", 70))
        elif k == "kicker":
            draw_kicker(draw, layer, o["text"], o.get("sub"), t - a, alpha)
        elif k == "lower":
            draw_lower(draw, o["title"], o["sub"], t - a, alpha)
        elif k == "legend":
            draw_legend(draw, t - a, alpha)
        elif k == "ladder":
            draw_ladder(draw, t - a, window(t, a, b, 0.5), scene)
        elif k == "bars":
            draw_bars(draw, o, t - a, window(t, a, b, 0.5))
        elif k == "hand":
            draw_hand(draw, d, local, scene)
        elif k == "clock":
            draw_clock(draw, scene, t, d, local, alpha)


def mmss(seconds: float) -> str:
    return f"{int(seconds // 60)}:{int(seconds % 60):02d}"


def draw_clock(draw, scene, t, d, local, alpha):
    """Their time and yours side by side, and how much faster theirs runs, from the telemetry."""
    s = shot(scene["shot"])
    at = scene["start"] + local
    back = s.telemetry(max(0, at - 15))
    speed = max(1.0, (d["tick"] - back["tick"]) / 60 / ((at - max(0, at - 15)) / FPS)) if at else 1.0
    x0, y0, w, h = W / 2 - 600, H - 250, 1200, 170
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 22, fill=rgba(PANEL, 0.9 * alpha))
    for i, (label, value, color) in enumerate([("THEIR TIME", mmss(d["tick"] / 60), ACCENT),
                                               ("YOUR TIME", mmss(t), INK)]):
        cx = x0 + 60 + i * 400
        draw.text((cx, y0 + 46), label, font=font(24, "Bold"), fill=rgba(MUTED, alpha), anchor="lm")
        spaced(draw, (cx, y0 + 112), value, font(78, "Black", True), rgba(color, alpha), 2, "lm")
    draw.text((x0 + 860, y0 + 46), "SPEED", font=font(24, "Bold"), fill=rgba(MUTED, alpha), anchor="lm")
    spaced(draw, (x0 + 860, y0 + 112), f"× {speed:.0f}", font(78, "Black", True), rgba(FIRE, alpha), 2, "lm")
    say = scene["line_starts"]
    pa = window(t, say[1], 1e9) * alpha
    if pa:
        draw.rounded_rectangle((W / 2 - 860, y0 - 60, W / 2 + 860, y0 - 10), 12, fill=rgba(PANEL, 0.85 * pa))
        draw.text((W / 2, y0 - 34), "for programmers: 60 ticks per simulated second  ·  deterministic: Kinetra's "
                  "random.h and math.h, no angles  ·  sensing is all pairs, O(n²)", font=font(24, "Medium"),
                  fill=rgba(INK, pa), anchor="mm")


def draw_skills(draw, sub, alpha, age):
    x, y = sub["p"]
    r = 30
    draw.ellipse((x - r, y - r, x + r, y + r), outline=rgba(ACCENT, alpha), width=4)
    known = [name for bit, name in enumerate(CRAFTS) if sub["know"] >> bit & 1]
    x0, y0 = x + 70, y - 150
    if x0 + 560 > W:
        x0 = x - 630
    draw.line((x + 22, y - 22, x0 + (0 if x0 > x else 560), y0 + 40), fill=rgba(ACCENT, alpha), width=3)
    draw.rounded_rectangle((x0, y0, x0 + 560, y0 + 150), 12, fill=rgba(PANEL, 0.85 * alpha))
    spaced(draw, (x0 + 22, y0 + 34), f"THIS GRAZER KNOWS {len(known)} CRAFTS", font(26, "Bold"), rgba(INK, alpha), 1.2,
           "lm")
    draw.text((x0 + 22, y0 + 64), f"generation {sub['gen']}  ·  taught, not inherited  ·  spark = fire", font=font(19, "Medium"),
              fill=rgba(MUTED, alpha), anchor="lm")
    cx = x0 + 22
    for i, name in enumerate(CRAFTS):
        on = name in known
        show = ease((age - 0.25 - i * 0.12) / 0.3) * alpha
        fnt = font(17, "Bold")
        w = text_width(name, fnt, 1) + 20
        draw.rounded_rectangle((cx, y0 + 94, cx + w, y0 + 128), 8,
                               fill=rgba(ACCENT if on else (60, 70, 72), show), outline=None)
        spaced(draw, (cx + 10, y0 + 111), name, fnt, rgba((12, 20, 14) if on else MUTED, show), 1, "lm")
        cx += w + 8


def draw_kicker(draw, layer, text, sub, age, alpha):
    if age < 0.35:
        flash = Image.new("RGBA", (W, H), rgba((255, 236, 200), 0.35 * (1 - age / 0.35)))
        layer.alpha_composite(flash)
    scale = 1 + 0.25 * (1 - ease(age / 0.4))
    fnt = font(int(118 * scale), "Black", True)
    y = 250
    for dx, dy in ((0, 6),):
        spaced(draw, (W / 2 + dx, y + dy), text, fnt, rgba((0, 0, 0), 0.5 * alpha), 6, "mm")
    width = spaced(draw, (W / 2, y), text, fnt, rgba(FIRE, alpha), 6, "mm")
    sweep = ease((age - 0.15) / 0.5) * width
    draw.rectangle((W / 2 - sweep / 2, y + 74, W / 2 + sweep / 2, y + 80), fill=rgba(INK, alpha))
    if sub:
        spaced(draw, (W / 2, y + 116), sub.upper(), font(26, "Mono"), rgba(INK, alpha * ease((age - 0.3) / 0.4)), 3, "mm")


def draw_lower(draw, title, sub, age, alpha):
    x, y = 96, H - 236
    grow = ease(age / 0.5)
    draw.rectangle((x, y, x + 8, y + 116 * grow), fill=rgba(ACCENT, alpha))
    shift = (1 - ease((age - 0.1) / 0.5)) * -40
    a2 = alpha * ease((age - 0.1) / 0.4)
    spaced(draw, (x + 34 + shift, y + 34), title.upper(), font(56, "Black", True), rgba(INK, a2), 3, "lm")
    draw.text((x + 34 + shift, y + 92), sub, font=font(28, "Medium"), fill=rgba(MUTED, a2), anchor="lm")


def draw_legend(draw, age, alpha):
    items = [("GRAZER", "grazer"), ("HUNTER", "hunter"), ("FOOD", "food"), ("CALLING", "call")]
    x, y = 96, H - 120
    draw.rounded_rectangle((x - 20, y - 40, x + 900, y + 40), 14, fill=rgba(PANEL, 0.78 * alpha))
    for i, (name, kind) in enumerate(items):
        a = alpha * ease((age - i * 0.15) / 0.35)
        cx = x + 22 + i * 222
        if kind == "grazer":
            draw.ellipse((cx - 15, y - 15, cx + 15, y + 15), fill=rgba(TRIBE_RGB[0], a))
        elif kind == "hunter":
            draw.ellipse((cx - 18, y - 18, cx + 18, y + 18), fill=rgba(TRIBE_RGB[0], a))
            draw.ellipse((cx - 11, y - 11, cx + 11, y + 11), fill=rgba((5, 5, 5), a))
        elif kind == "food":
            draw.ellipse((cx - 9, y - 9, cx + 9, y + 9), fill=rgba((118, 214, 72), a))
        else:
            draw.ellipse((cx - 11, y - 11, cx + 11, y + 11), fill=rgba(TRIBE_RGB[0], a))
            draw.ellipse((cx - 20, y - 20, cx + 20, y + 20), outline=rgba((210, 220, 225), a), width=2)
        spaced(draw, (cx + 34, y), name, font(24, "Bold"), rgba(INK, a), 2, "lm")


def draw_ladder(draw, age, alpha, scene):
    if alpha <= 0:
        return
    n = len(LADDER)
    x0, x1, y = 150, W - 150, H - 120
    draw.rounded_rectangle((x0 - 60, y - 70, x1 + 60, y + 62), 16, fill=rgba(PANEL, 0.8 * alpha))
    step = (x1 - x0) / (n - 1)
    begin, end = scene["line_starts"][0] + 1.6, scene["line_starts"][0] + 6.4
    lit = [age >= (0 if i == 0 else begin - scene["overlays"][0]["a"] + (end - begin) * (i - 1) / (n - 2))
           for i in range(n)]
    for i in range(n - 1):
        color = ACCENT if lit[i + 1] else (70, 80, 82)
        draw.line((x0 + i * step + 18, y - 14, x0 + (i + 1) * step - 18, y - 14), fill=rgba(color, alpha), width=4)
    for i, (name, when) in enumerate(LADDER):
        cx = x0 + i * step
        on = lit[i]
        r = 14 if on else 10
        draw.ellipse((cx - r, y - 14 - r, cx + r, y - 14 + r), fill=rgba(FIRE if i == 0 else ACCENT, alpha) if on
                     else rgba((70, 80, 82), alpha))
        spaced(draw, (cx, y + 20), name.upper(), font(22, "Bold"), rgba(INK if on else MUTED, alpha), 1.5, "mm")
        draw.text((cx, y + 46), when, font=font(17, "Mono"), fill=rgba(MUTED, alpha), anchor="mm")
    draw.text((x0 - 40, y - 52), "ONE TRIBE'S CLIMB  ·  SEED 1  ·  SIMULATED MINUTES", font=font(16, "Mono"),
              fill=rgba(MUTED, alpha), anchor="lm")


TRIBE_RGB = [tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) for _, c in TRIBES]


def draw_bars(draw, o, age, alpha):
    if alpha <= 0:
        return
    values = o["values"]
    target = o.get("to")
    x0, y0, w = W - 640, 210, 560
    draw.rounded_rectangle((x0 - 30, y0 - 50, x0 + w + 20, y0 + 420), 18, fill=rgba(PANEL, 0.82 * alpha))
    morph = smooth((age - 1.0) / o.get("morph", 1)) if target else 0
    spaced(draw, (x0, y0), o["label"], font(24, "Mono"), rgba(ACCENT, alpha), 2, "lm")
    for i, (name, _) in enumerate(TRIBES):
        v = values[i] + ((target[i] - values[i]) * morph if target else 0)
        y = y0 + 60 + i * 88
        a = alpha * ease((age - 0.15 * i) / 0.4)
        draw.text((x0, y), f"{name.upper()} SCHOOL", font=font(26, "Bold"), fill=rgba(INK, a), anchor="lm")
        length = (w - 110) * v / 100 * ease((age - 0.15 * i) / 0.6)
        draw.rounded_rectangle((x0, y + 22, x0 + w - 110, y + 44), 6, fill=rgba((40, 50, 52), a))
        if length > 1:
            draw.rounded_rectangle((x0, y + 22, x0 + max(12, length), y + 44), 6, fill=rgba(TRIBE_RGB[i], a))
        gone = target and target[i] == 0 and morph >= 1
        draw.text((x0 + w - 4, y + 33), "GONE" if gone else str(round(v)), font=font(30, "Black", True),
                  fill=rgba(RED if gone else INK, a), anchor="rm")


# The frames of the hand shot that the director right-clicks in (feed= in shoot.sh): the first
# falls on "a right click drops food".
HAND_CLICKS = (180, 300)


def draw_hand(draw, d, local, scene):
    ppu = d["ppu"]
    for click in HAND_CLICKS:
        age = (local + scene["start"] - click) / FPS
        if not 0 <= age <= 1.6 or not d.get("sub"):
            continue
        # The director right-clicks 1.5 units right and 1 up of the creature (director.inc).
        x, y = d["sub"]["p"][0] + 1.5 * ppu, d["sub"]["p"][1] - 1.0 * ppu
        for k in range(3):
            r = 20 + 120 * ease((age - k * 0.15) / 0.9)
            a = clamp(1 - (age - k * 0.15) / 0.9) if age > k * 0.15 else 0
            draw.ellipse((x - r, y - r, x + r, y + r), outline=rgba(ACCENT, a), width=4)
        pill(draw, x + 40, y - 70, "RIGHT CLICK", clamp(1.6 - age), size=24)
    scattered = d["t"]["scattered"]
    if scattered:
        alpha = ease((local + scene["start"] - HAND_CLICKS[0]) / FPS / 0.6)
        x0, y0 = W - 520, 150
        draw.rounded_rectangle((x0, y0, x0 + 440, y0 + 112), 14, fill=rgba(PANEL, 0.85 * alpha))
        spaced(draw, (x0 + 24, y0 + 34), "RUN TOUCHED BY HAND", font(24, "Bold"), rgba(RED, alpha), 2, "lm")
        draw.text((x0 + 24, y0 + 76), f"{scattered} pieces of food scattered", font=font(24, "Medium"),
                  fill=rgba(INK, alpha), anchor="lm")


# ---------------------------------------------------------------- brain: a push-in and two callouts

PANEL_BOX = (1659, 150, 1907, 653)
FOCUS = (720, 102, 1920, 777)  # the crop shown full screen while the panel is explained


def brain_zoom(img: Image.Image, z: float) -> Image.Image:
    if z <= 0.001:
        return img
    box = tuple(a + (b - a) * z for a, b in zip((0, 0, W, H), FOCUS))
    return img.resize((W, H), Image.BILINEAR, box=box)


def to_zoomed(p, z):
    box = tuple(a + (b - a) * z for a, b in zip((0, 0, W, H), FOCUS))
    sx = W / (box[2] - box[0])
    return ((p[0] - box[0]) * sx, (p[1] - box[1]) * sx)


def draw_brain(draw, scene, t, d, z):
    say = scene["line_starts"]
    if d.get("sub") and d["sel"]:
        alpha = window(t, say[1] + 0.9, say[2] - 0.2)
        callout(draw, to_zoomed(d["sub"]["p"], z), "PIP", alpha, radius=34 * (1 + 0.6 * z), direction=(1, 1))
    left = window(t, say[2], say[4] + 0.4)
    right = window(t, say[2] + 3.4, say[4] + 0.4)
    x0, y0 = to_zoomed((PANEL_BOX[0], PANEL_BOX[1]), z)
    x1, y1 = to_zoomed((PANEL_BOX[2], PANEL_BOX[3]), z)
    if left:
        ix0, iy0 = to_zoomed((1666, 230), z)
        ix1, iy1 = to_zoomed((1730, 646), z)
        draw.rounded_rectangle((ix0 - 8, iy0, ix1 + 6, iy1), 8, outline=rgba(ACCENT, left), width=4)
        tx = ix0 - 120
        draw.line((ix0 - 10, (iy0 + iy1) / 2, tx, (iy0 + iy1) / 2), fill=rgba(ACCENT, left), width=3)
        box_w = 470
        draw.rounded_rectangle((tx - box_w, (iy0 + iy1) / 2 - 120, tx, (iy0 + iy1) / 2 + 120), 14,
                               fill=rgba(PANEL, 0.88 * left))
        cx, cy = tx - box_w + 28, (iy0 + iy1) / 2 - 80
        spaced(draw, (cx, cy), "WHAT PIP SENSES  ·  32", font(32, "Black", True), rgba(ACCENT, left), 2, "lm")
        for i, row in enumerate(["food: ahead, left, near", "its speed and hunger",
                                 "neighbours, rocks, hunters", "calls it hears"]):
            draw.text((cx, cy + 50 + i * 40), row, font=font(26, "Medium"), fill=rgba(INK, left), anchor="lm")
    if right:
        ox0, oy0 = to_zoomed((1852, 400), z)
        ox1, oy1 = to_zoomed((1902, 540), z)
        draw.rounded_rectangle((ox0 - 6, oy0, ox1, oy1), 8, outline=rgba(FIRE, right), width=4)
        ty = min(H - 150, oy1 + 120)
        draw.line(((ox0 + ox1) / 2, oy1 + 4, (ox0 + ox1) / 2, ty - 50), fill=rgba(FIRE, right), width=3)
        bx1 = min(W - 30, ox1)
        draw.rounded_rectangle((bx1 - 470, ty - 50, bx1, ty + 80), 14, fill=rgba(PANEL, 0.88 * right))
        spaced(draw, (bx1 - 442, ty - 10), "WHAT PIP DOES", font(32, "Black", True), rgba(FIRE, right), 2, "lm")
        draw.text((bx1 - 442, ty + 38), "forward  ·  turn  ·  call", font=font(26, "Medium"), fill=rgba(INK, right),
                  anchor="lm")
    middle = window(t, say[3], say[4] + 0.4)
    if middle:
        mx, my = to_zoomed(((PANEL_BOX[0] + PANEL_BOX[2]) / 2, PANEL_BOX[1] + 60), z)
        bx0, by0 = max(30, mx - 560), 120
        draw.line((mx, my, mx, by0 + 120), fill=rgba(INK, middle), width=3)
        draw.rounded_rectangle((bx0, by0, bx0 + 520, by0 + 120), 14, fill=rgba(PANEL, 0.9 * middle))
        spaced(draw, (bx0 + 28, by0 + 40), "12 HIDDEN NEURONS", font(32, "Black", True), rgba(INK, middle), 2, "lm")
        draw.text((bx0 + 28, by0 + 86), "435 weights: they are Pip's genes", font=font(26, "Medium"),
                  fill=rgba(MUTED, middle), anchor="lm")
    lock = window(t, say[4], 1e9)
    if lock and d["lock"]:
        pill(draw, 96, H - 150, "CAMERA LOCKED ON PIP", lock, size=28)


# ---------------------------------------------------------------- cards


def draw_chapter_card(img, draw, intro, t):
    a = window(t, 0, INTRO, 0.25)
    if a <= 0:
        return img
    img = Image.blend(img, Image.new("RGB", (W, H), (5, 9, 11)), 0.72 * a)
    draw = ImageDraw.Draw(img)
    slide = (1 - ease(t / 0.45)) * 120
    spaced(draw, (W / 2 - 40 + slide, H / 2 - 10), intro["n"], font(220, "Black", True), rgba(ACCENT, a), 0, "rm")
    spaced(draw, (W / 2 + 10 - slide, H / 2 - 40), intro["title"], font(130, "Black", True), rgba(INK, a), 8, "lm")
    draw.text((W / 2 + 14 - slide, H / 2 + 60), intro["sub"], font=font(36, "Medium"), fill=rgba(MUTED, a),
              anchor="lm")
    return img


def ken_burns(base: Image.Image, t: float, seconds: float) -> Image.Image:
    z = 0.06 * t / max(seconds, 1)
    box = (W * z / 2, H * z / 2, W - W * z / 2, H - H * z / 2)
    return base.resize((W, H), Image.BILINEAR, box=box)


def card_frame(scene, t) -> Image.Image:
    name, frame = scene["bg"]
    img = ken_burns(blurred(name, frame), t, scene["seconds"])
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    globals()["card_" + scene["card"]](draw, layer, scene, t)
    img = img.convert("RGBA")
    img.alpha_composite(layer)
    return img.convert("RGB")


def card_title(draw, layer, scene, t):
    if t < 0.3:
        layer.alpha_composite(Image.new("RGBA", (W, H), rgba((255, 255, 255), 0.6 * (1 - t / 0.3))))
    a = ease(t / 0.4)
    scale = 1 + 0.08 * (1 - ease(t / 0.8))
    spaced(draw, (W / 2, H / 2 - 150), "KINETRA LAB  ·  v0.2.0", font(34, "Mono"), rgba(ACCENT, a), 6, "mm")
    big = font(int(150 * scale), "Black", True)
    spaced(draw, (W / 2, H / 2 - 30), "BUILT", big, rgba(INK, a), 4, "mm")
    spaced(draw, (W / 2, H / 2 + 120), "TO LAST?", big, rgba(INK, a * ease((t - 0.2) / 0.4)), 4, "mm")
    sweep = ease((t - 0.4) / 0.6) * 700
    draw.rectangle((W / 2 - sweep / 2, H / 2 + 218, W / 2 + sweep / 2, H / 2 + 226), fill=rgba(ACCENT, a))


def card_goal(draw, layer, scene, t):
    say = scene["line_starts"]
    a0 = window(t, 0.2, say[1] + 0.05, 0.25)
    spaced(draw, (W / 2, 400), "v0.1.0  ·  THE FIRST RELEASE", font(36, "Mono"), rgba(MUTED, a0), 4, "mm")
    width = spaced(draw, (W / 2, 520), "SURVIVE", font(170, "Black", True), rgba(INK, a0), 10, "mm")
    strike = ease((t - say[0] - 2.2) / 0.4) * width
    if strike > 0:
        draw.rectangle((W / 2 - width / 2, 512, W / 2 - width / 2 + strike, 526), fill=rgba(ACCENT, a0))
    spaced(draw, (W / 2, 660), "check.", font(40, "Mono"), rgba(ACCENT, a0 * ease((t - say[0] - 2.4) / 0.3)), 4, "mm")
    a1 = window(t, say[1] + 0.15, 1e9)
    lift = (1 - ease((t - say[1] - 0.15) / 0.5)) * 40
    spaced(draw, (W / 2, 190 + lift), "v0.2.0  ·  THE QUESTION", font(34, "Mono"), rgba(ACCENT, a1), 4, "mm")
    spaced(draw, (W / 2, 280 + lift), "CAN THEY BUILD SOMETHING", font(84, "Black", True), rgba(INK, a1), 3, "mm")
    spaced(draw, (W / 2, 380 + lift), "THAT OUTLIVES THEM?", font(84, "Black", True), rgba(INK, a1), 3, "mm")
    for i in range(3):
        draw_pillar(draw, i, ease((t - say[2 + i]) / 0.45))


# The three parts of the question: the goal card asks them, the chapters answer them one by one,
# and the answer card gives each its verdict.
PILLARS = [("1", "A CAMP", "that outlives", "its builder"),
           ("2", "KNOW-HOW", "that outlives", "its inventor"),
           ("3", "A WORLD", "you can", "come back to")]


def draw_pillar(draw, i, a, verdict=None, va=0.0):
    if a <= 0:
        return
    n, name, s1, s2 = PILLARS[i]
    cx = W / 2 + (i - 1) * 520
    y = 560 + (1 - a) * 50
    draw.rounded_rectangle((cx - 230, y, cx + 230, y + 290), 20, fill=rgba(PANEL, 0.85 * a),
                           outline=rgba(ACCENT, a), width=3)
    spaced(draw, (cx, y + 70), n, font(64, "Black", True), rgba(ACCENT, a), 0, "mm")
    spaced(draw, (cx, y + 150), name, font(62, "Black", True), rgba(INK, a), 5, "mm")
    draw.text((cx, y + 210), s1, font=font(30, "Medium"), fill=rgba(MUTED, a), anchor="mm")
    draw.text((cx, y + 248), s2, font=font(30, "Medium"), fill=rgba(MUTED, a), anchor="mm")
    if verdict and va > 0:
        text, note, color = verdict
        drop = (1 - ease(va)) * -30
        box = (cx - 200, y + 320 + drop, cx + 200, y + 420 + drop)
        draw.rounded_rectangle(box, 16, fill=rgba(color, 0.95 * min(1, va)))
        spaced(draw, (cx, box[1] + 38), text, font(44, "Black", True), rgba((12, 20, 14), min(1, va)), 4, "mm")
        draw.text((cx, box[1] + 78), note, font=font(22, "Bold"), fill=rgba((25, 35, 28), min(1, va)), anchor="mm")


def card_launcher(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.5)
    shot_img = Image.open(MEDIA / "launcher-evo.png").convert("RGB")
    frame = shot_img.resize((960, 540), Image.LANCZOS, box=(560, 250, 1360, 700))
    x, y = 120, 250 + (1 - a) * 40
    shadow = Image.new("RGBA", (1000, 580), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((20, 20, 980, 560), 18, fill=(0, 0, 0, int(140 * a)))
    layer.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(14)), (int(x - 20), int(y - 10)))
    mask = Image.new("L", (960, 540), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, 960, 540), 16, fill=int(255 * a))
    layer.paste(frame.convert("RGBA"), (int(x), int(y)), mask)
    draw.rounded_rectangle((x, y, x + 960, y + 540), 16, outline=rgba((60, 75, 80), a), width=2)
    spaced(draw, (x, y - 40), "IN THE LAUNCHER: EVO", font(26, "Mono"), rgba(ACCENT, a), 3, "lm")
    hot = window(t, say[0] + 2.0, 1e9)
    if hot:
        # The SCHOOLS row of the screenshot, scaled with the crop (1.2 times).
        draw.rounded_rectangle((x + 140, y + 292, x + 820, y + 380), 8, outline=rgba(ACCENT, hot), width=5)
    rx = 1180
    rows = [("HABITATS", "start a fresh experiment"), ("SCHOOLS", "where each tribe learned, and its exam"),
            ("OPEN WORLD", "the shared world of this release")]
    for i, (name, sub) in enumerate(rows):
        ra = ease((t - 0.4 - i * 0.35) / 0.4)
        yy = 300 + i * 150
        hot = name == "SCHOOLS" and t > say[0] + 2.0
        draw.rounded_rectangle((rx, yy, rx + 620, yy + 118), 14, fill=rgba(PANEL, 0.85 * ra),
                               outline=rgba(ACCENT if hot else (60, 75, 80), ra), width=3 if hot else 2)
        spaced(draw, (rx + 28, yy + 42), name, font(40, "Black", True), rgba(INK, ra), 3, "lm")
        draw.text((rx + 28, yy + 86), sub, font=font(26, "Medium"), fill=rgba(MUTED, ra), anchor="lm")
    sa = window(t, say[2] + 4.2, 1e9)
    if sa:
        y0 = 800 + (1 - ease((t - say[2] - 4.2) / 0.4)) * 30
        draw.rounded_rectangle((rx, y0 - 30, rx + 620, y0 + 170), 16, fill=rgba(ACCENT, sa))
        dark = (12, 20, 14)
        spaced(draw, (rx + 28, y0 + 40), "48 / 48", font(92, "Black", True), rgba(dark, sa), 2, "lm")
        draw.text((rx + 30, y0 + 112), "duels won, by every school's graduates", font=font(28, "Bold"),
                  fill=rgba(dark, sa), anchor="lm")
        draw.text((rx + 30, y0 + 146), "against their own ancestor, on unseen seeds", font=font(22, "Medium"),
                  fill=rgba((30, 45, 30), sa), anchor="lm")
    # How a habitat's school works, under the screenshot.
    ca = window(t, say[1], 1e9)
    if ca:
        steps = [("8 CLASSES", "of 15 simulated minutes"), ("20-30", "generations each"),
                 ("1 GRADUATE", "the most children")]
        for i, (big, small) in enumerate(steps):
            sa2 = ease((t - say[1] - i * 1.0) / 0.4)
            cx = 120 + i * 330
            draw.rounded_rectangle((cx, 830, cx + 300, 950), 14, fill=rgba(PANEL, 0.85 * sa2 * ca))
            spaced(draw, (cx + 22, 870), big, font(36, "Black", True), rgba(ACCENT, sa2 * ca), 2, "lm")
            draw.text((cx + 22, 914), small, font=font(24, "Medium"), fill=rgba(INK, sa2 * ca), anchor="lm")
    la = window(t, say[3] + 1.0, 1e9)
    if la:
        draw.text((W - 120, 1010), "maze graduates = meadow graduates, in both habitats  ·  every maze class: Demo's line",
                  font=font(24, "Bold"), fill=rgba(FIRE, la), anchor="rm")


def card_chart(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (120, 150), "LOOKING FOR CLUES", font(30, "Mono"), rgba(ACCENT, a), 4, "lm")
    spaced(draw, (120, 215), "TWO EXPERIMENTS", font(70, "Black", True), rgba(INK, a), 3, "lm")
    # Calls.
    ca = window(t, say[1] - 0.2, 1e9)
    x0, y0 = 120, 330
    draw.rounded_rectangle((x0, y0, x0 + 780, y0 + 560), 20, fill=rgba(PANEL, 0.85 * ca))
    spaced(draw, (x0 + 40, y0 + 60), "DO CALLS HELP?", font(40, "Black", True), rgba(INK, ca), 2, "lm")
    draw.text((x0 + 40, y0 + 110), "hearing grazers vs. deaf controls, food in patches", font=font(24, "Medium"),
              fill=rgba(MUTED, ca), anchor="lm")
    grow = ease((t - say[1] - 0.6) / 0.8)
    for i, (name, color) in enumerate([("HEARING", ACCENT), ("DEAF", (121, 173, 191))]):
        yy = y0 + 200 + i * 110
        draw.text((x0 + 40, yy), name, font=font(28, "Bold"), fill=rgba(INK, ca), anchor="lm")
        draw.rounded_rectangle((x0 + 220, yy - 22, x0 + 220 + 440 * grow, yy + 22), 8, fill=rgba(color, ca))
    spaced(draw, (x0 + 40, y0 + 470), "NO MEASURED ADVANTAGE", font(36, "Black", True),
           rgba(FIRE, ca * ease((t - say[1] - 1.8) / 0.4)), 2, "lm")
    # Diligence.
    da = window(t, say[2] - 0.2, 1e9)
    x0 = 1020
    draw.rounded_rectangle((x0, y0, x0 + 780, y0 + 560), 20, fill=rgba(PANEL, 0.85 * da))
    spaced(draw, (x0 + 40, y0 + 60), "A WORK ETHIC GENE", font(40, "Black", True), rgba(INK, da), 2, "lm")
    draw.text((x0 + 40, y0 + 110), "mean grazers with hunters  ·  8 seeds", font=font(24, "Medium"),
              fill=rgba(MUTED, da), anchor="lm")
    grow = ease((t - say[2] - 1.2) / 1.0)
    for i, (name, value, color) in enumerate([("DILIGENT", 110, ACCENT), ("LAZY", 78, (121, 173, 191))]):
        yy = y0 + 190 + i * 90
        draw.text((x0 + 40, yy), name, font=font(28, "Bold"), fill=rgba(INK, da), anchor="lm")
        end = x0 + 220 + 4 * value * grow
        draw.rounded_rectangle((x0 + 220, yy - 22, end, yy + 22), 8, fill=rgba(color, da))
        draw.text((end + 14, yy), str(round(value * grow)), font=font(34, "Black", True), fill=rgba(INK, da),
                  anchor="lm")
    dots = ease((t - say[2] - 4.4) / 0.6)
    if dots > 0:
        draw.text((x0 + 40, y0 + 370), "when it could evolve, diligence fell in", font=font(24, "Medium"),
                  fill=rgba(MUTED, da * dots), anchor="lm")
        for k in range(48):
            cx, cy = x0 + 52 + (k % 24) * 29, y0 + 420 + (k // 24) * 34
            fell = k < 45
            on = ease((t - say[2] - 4.7 - k * 0.04) / 0.2)
            draw.ellipse((cx - 10, cy - 10, cx + 10, cy + 10), fill=rgba(RED if fell else ACCENT, da * on))
        spaced(draw, (x0 + 740, y0 + 370), "45 OF 48", font(34, "Black", True), rgba(RED, da * dots), 2, "rm")
    fa = window(t, say[3], 1e9)
    if fa:
        spaced(draw, (W / 2, 960), "FREE RIDERS. EVEN HERE.", font(44, "Black", True), rgba(FIRE, fa), 4, "mm")


_GIFS = {}


def gif_frame(name: str, t: float) -> Image.Image:
    """A frame of one of the labs' clips in docs/media, looping."""
    if name not in _GIFS:
        clip = Image.open(MEDIA / f"{name}.gif")
        frames, durations = [], []
        for i in range(clip.n_frames):
            clip.seek(i)
            frames.append(clip.convert("RGB"))
            durations.append(clip.info.get("duration", 66) / 1000)
        _GIFS[name] = (frames, durations, sum(durations))
    frames, durations, total = _GIFS[name]
    t = t % total
    for frame, d in zip(frames, durations):
        if t < d:
            return frame
        t -= d
    return frames[-1]


def card_origins(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (W / 2, 150), "WHERE THEIR BRAINS COME FROM", font(34, "Mono"), rgba(ACCENT, a), 6, "mm")
    spaced(draw, (W / 2, 235), "SCHOOL, IN THE OTHER LABS", font(84, "Black", True), rgba(INK, a), 3, "mm")
    teachers = [("demo-clip", "DEMO", "agents walk to a goal", "past each other"),
                ("dotio-clip", "DOTIO", "enemies on patrol", "and on the chase"),
                ("i4sim-clip", "I4SIM", "shuttles crossing", "a factory floor")]
    tw, th = 520, 292
    for i, (clip, name, s1, s2) in enumerate(teachers):
        ta = ease((t - say[1 + i]) / 0.45)
        if ta <= 0:
            continue
        x = W / 2 + (i - 1) * 580 - tw / 2
        y = 320 + (1 - ta) * 40
        frame = gif_frame(clip, t - say[1 + i]).resize((tw, th), Image.LANCZOS)
        mask = Image.new("L", (tw, th), 0)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, tw, th), 14, fill=int(255 * ta))
        layer.paste(frame.convert("RGBA"), (int(x), int(y)), mask)
        color = TRIBE_RGB[i]
        tribe = window(t, say[6], 1e9)
        draw.rounded_rectangle((x, y, x + tw, y + th), 14, outline=rgba(color if tribe else (60, 75, 80), ta),
                               width=6 if tribe else 2)
        spaced(draw, (x + 4, y + th + 40), name, font(44, "Black", True), rgba(INK, ta), 4, "lm")
        draw.text((x + 4, y + th + 84), f"{s1} {s2}", font=font(26, "Medium"), fill=rgba(MUTED, ta), anchor="lm")
        if tribe:
            draw.ellipse((x + tw - 44, y + th + 22, x + tw - 8, y + th + 58), fill=rgba(color, tribe))
            draw.text((x + tw - 56, y + th + 40), f"TRIBE {i}", font=font(24, "Bold"), fill=rgba(color, tribe),
                      anchor="rm")
    la = window(t, say[4], say[6] - 0.2)
    if la:
        draw.rounded_rectangle((260, 800, W - 260, 960), 18, fill=rgba(PANEL, 0.9 * la), outline=rgba(ACCENT, la),
                               width=3)
        spaced(draw, (W / 2, 845), "60,000 LESSONS:  COPY THE TEACHER'S NEXT MOVE", font(40, "Black", True),
               rgba(INK, la), 2, "mm")
        draw.text((W / 2, 905), "for programmers: 32 senses in, the teacher's change of velocity out,"
                  " a step of gradient descent per lesson", font=font(24, "Medium"), fill=rgba(MUTED, la), anchor="mm")
        food = window(t, say[5], 1e9)
        if food:
            spaced(draw, (W / 2, 1000), "IN EVO, FOOD TAKES THE PLACE OF THE GOAL", font(34, "Black", True),
                   rgba(FIRE, food * la), 3, "mm")
    ea = window(t, say[6] + 2.6, 1e9)
    if ea:
        spaced(draw, (W / 2, 880), "THEN: NO TEACHER.  NO SCORE.", font(64, "Black", True), rgba(INK, ea), 4, "mm")
        draw.text((W / 2, 950), "only who eats, and who has children", font=font(32, "Medium"), fill=rgba(MUTED, ea),
                  anchor="mm")


def card_memory(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease((t - say[0]) / 0.4)
    spaced(draw, (W / 2, 190), "HOW ANYTHING PASSES ON", font(34, "Mono"), rgba(ACCENT, a), 6, "mm")
    spaced(draw, (W / 2, 280), "THREE WAYS TO OUTLIVE YOU", font(90, "Black", True), rgba(INK, a), 3, "mm")
    columns = [("GENES", ACCENT, ["the brain you're born with", "copied to your children,", "with small mutations"],
                "not what you learned"),
               ("KNOW-HOW", FIRE, ["the crafts: taught by a parent,", "or at the tribe's fire"],
                "lost with the last who knows"),
               ("THE WORLD", TRIBE_RGB[1], ["saved whole: every creature,", "every camp, every fire"],
                "part three")]
    for i, (name, color, rows, note) in enumerate(columns):
        ca = ease((t - say[1 + i]) / 0.45)
        if ca <= 0:
            continue
        cx = W / 2 + (i - 1) * 560
        y = 400 + (1 - ca) * 50
        draw.rounded_rectangle((cx - 255, y, cx + 255, y + 470), 22, fill=rgba(PANEL, 0.88 * ca),
                               outline=rgba(color, ca), width=4)
        spaced(draw, (cx, y + 80), name, font(66, "Black", True), rgba(color, ca), 5, "mm")
        for k, row in enumerate(rows):
            draw.text((cx, y + 170 + k * 44), row, font=font(30, "Medium"), fill=rgba(INK, ca), anchor="mm")
        draw.rounded_rectangle((cx - 210, y + 380, cx + 210, y + 440), 14, fill=rgba(color, 0.2 * ca))
        draw.text((cx, y + 410), note, font=font(28, "Bold"), fill=rgba(color, ca), anchor="mm")


def card_you(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (W / 2, 170), "YOUR TURN", font(34, "Mono"), rgba(ACCENT, a), 6, "mm")
    spaced(draw, (W / 2, 260), "YOU AND THE WORLD", font(96, "Black", True), rgba(INK, a), 4, "mm")
    columns = [("NOW", ACCENT, ["right click: drop food", "light a fire with the hand", "name a creature"], 0.2),
               ("PLANNED", TRIBE_RGB[1], ["in your browser  ·  v0.3", "records and replays  ·  v0.7"], say[0]),
               ("MY IDEAS", FIRE, ["droughts, floods, hunters", "a creature's family tree", "issues 616 and 617"],
                say[1])]
    for i, (name, color, rows, start) in enumerate(columns):
        ca = ease((t - start) / 0.45)
        if ca <= 0:
            continue
        cx = W / 2 + (i - 1) * 560
        y = 360 + (1 - ca) * 40
        draw.rounded_rectangle((cx - 255, y, cx + 255, y + 400), 22, fill=rgba(PANEL, 0.88 * ca),
                               outline=rgba(color, ca), width=4)
        spaced(draw, (cx, y + 70), name, font(56, "Black", True), rgba(color, ca), 5, "mm")
        for k, row in enumerate(rows):
            draw.text((cx, y + 160 + k * 52), row, font=font(30, "Medium"), fill=rgba(INK, ca), anchor="mm")
    qa = ease((t - say[2]) / 0.45)
    if qa > 0:
        y = 830 + (1 - qa) * 20
        draw.rounded_rectangle((W / 2 - 620, y, W / 2 + 620, y + 130), 20, fill=rgba(ACCENT, qa))
        spaced(draw, (W / 2, y + 65), "WHAT WOULD YOU DO IN THIS WORLD?", font(50, "Black", True),
               rgba((12, 20, 14), qa), 3, "mm")


def card_answer(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (W / 2, 190), "THE ANSWER, SO FAR", font(34, "Mono"), rgba(ACCENT, a), 4, "mm")
    spaced(draw, (W / 2, 280), "CAN THEY BUILD SOMETHING", font(84, "Black", True), rgba(INK, a), 3, "mm")
    spaced(draw, (W / 2, 380), "THAT OUTLIVES THEM?", font(84, "Black", True), rgba(INK, a), 3, "mm")
    verdicts = [("YES", "built on for generations", ACCENT),
                ("YES, IF", "someone is left to teach it", ACCENT),
                ("OPEN", "two of four tribes are gone", FIRE)]
    for i in range(3):
        draw_pillar(draw, i, a, verdicts[i], (t - say[1 + i]) / 0.35)


def card_next(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (W / 2, 170), "WHERE IT GOES FROM HERE", font(34, "Mono"), rgba(ACCENT, a), 6, "mm")
    spaced(draw, (W / 2, 260), "OPEN QUESTIONS", font(96, "Black", True), rgba(INK, a), 4, "mm")
    rows = [("Can different tribes live side by side?", "regions far apart, materials far from home, roads", "v0.3"),
            ("Why call, if nobody gains?", "calls that pay the caller", "v0.4"),
            ("Why work, if it doesn't pay you?", "work that pays the worker", "v0.5"),
            ("What does a habitat really teach?", "an exam that shows it", "LATER")]
    for i, (question, experiment, version) in enumerate(rows):
        ra = ease((t - say[1 + i]) / 0.45)
        if ra <= 0:
            continue
        y = 360 + i * 135 + (1 - ra) * 30
        draw.rounded_rectangle((180, y, W - 180, y + 112), 16, fill=rgba(PANEL, 0.88 * ra),
                               outline=rgba((60, 75, 80), ra), width=2)
        draw.text((220, y + 38), question, font=font(38, "Bold"), fill=rgba(INK, ra), anchor="lm")
        draw.text((220, y + 82), "→  " + experiment, font=font(28, "Medium"), fill=rgba(MUTED, ra), anchor="lm")
        tag = font(32, "Black", True)
        w = draw.textlength(version, font=tag) + 48
        draw.rounded_rectangle((W - 220 - w, y + 30, W - 220, y + 82), 12,
                               fill=rgba(ACCENT if version != "LATER" else (60, 75, 80), ra))
        draw.text((W - 220 - w / 2, y + 56), version, font=tag, fill=rgba((12, 20, 14), ra), anchor="mm")
    wa = ease((t - say[5]) / 0.45)
    if wa > 0:
        y = 920 + (1 - wa) * 20
        draw.rounded_rectangle((W / 2 - 430, y, W / 2 + 430, y + 90), 18, fill=rgba(ACCENT, wa))
        spaced(draw, (W / 2, y + 45), "v0.3  ·  THE WHOLE LAB IN YOUR BROWSER", font(36, "Black", True),
               rgba((12, 20, 14), wa), 2, "mm")
    draw.text((W / 2, H - 50), "planned, not promised: the roadmap is on GitHub", font=font(24, "Medium"),
              fill=rgba(MUTED, a), anchor="mm")


def icon(draw, kind, cx, cy, a):
    c = rgba(ACCENT, a)
    if kind == 0:
        for r in (22, 44, 66):
            draw.ellipse((cx - r, cy - r * 0.6, cx + r, cy + r * 0.6), outline=c, width=3)
        draw.ellipse((cx + 50, cy - 18, cx + 64, cy - 4), fill=rgba(FIRE, a))
    elif kind == 1:
        draw.line((cx - 80, cy + 30, cx - 20, cy - 10, cx + 30, cy + 10, cx + 80, cy - 30), fill=c, width=8,
                  joint="curve")
        for x in (-80, 80):
            draw.ellipse((cx + x - 16, cy + (30 if x < 0 else -30) - 16, cx + x + 16, cy + (30 if x < 0 else -30) + 16),
                         fill=rgba(FIRE, a))
    else:
        draw.rounded_rectangle((cx - 80, cy - 52, cx + 80, cy + 52), 10, outline=c, width=4)
        draw.line((cx - 80, cy - 26, cx + 80, cy - 26), fill=c, width=4)
        for k in range(3):
            draw.ellipse((cx - 68 + k * 16, cy - 44, cx - 60 + k * 16, cy - 36), fill=c)
        draw.ellipse((cx - 14, cy - 6, cx + 14, cy + 22), fill=rgba(TRIBE_RGB[3], a))


def card_end(draw, layer, scene, t):
    say = scene["line_starts"]
    a = ease(t / 0.4)
    spaced(draw, (W / 2, 210), "KINETRA LAB", font(120, "Black", True), rgba(INK, a), 10, "mm")
    draw.text((W / 2, 300), "an AI coding agent builds it; one human directs", font=font(32, "Medium"),
              fill=rgba(MUTED, a), anchor="mm")
    rows = [("TRY IT", "launcher  >  EVO  >  OPEN WORLD", 0.3),
            ("TELL ME", "your ideas, and which tribe lasts  ·  v0.2.0 discussion", say[0] + 1.2),
            ("FOLLOW", "star SMB-M87/Kinetra-Lab on GitHub", say[1] + 0.8)]
    for i, (k, v, start) in enumerate(rows):
        ra = ease((t - start) / 0.4)
        y = 430 + i * 130
        hot = i == 2
        draw.rounded_rectangle((W / 2 - 560, y, W / 2 + 560, y + 100), 16,
                               fill=rgba(ACCENT if hot else PANEL, (0.95 if hot else 0.85) * ra))
        spaced(draw, (W / 2 - 520, y + 50), k, font(34, "Black", True), rgba((12, 20, 14) if hot else ACCENT, ra), 4,
               "lm")
        draw.text((W / 2 - 300, y + 50), v, font=font(34, "SemiBold"), fill=rgba((12, 20, 14) if hot else INK, ra),
                  anchor="lm")
    spaced(draw, (W / 2, 900), "GITHUB.COM/SMB-M87/KINETRA-LAB", font(30, "Mono"), rgba(MUTED, a), 4, "mm")


# ---------------------------------------------------------------- the frame


def hud(draw, scene, global_frame, total, chapters):
    a = 0.85
    current = scene.get("hud") or ([c for c in chapters if c["frame"] <= global_frame][-1]["title"] if chapters else "")
    brand = spaced(draw, (60, 52), "KINETRA LAB", font(22, "Black", True), rgba(INK, a), 3, "lm")
    draw.rectangle((60 + brand + 18, 42, 60 + brand + 20, 62), fill=rgba(MUTED, 0.6))
    spaced(draw, (60 + brand + 38, 52), current.upper(), font(20, "Mono"), rgba(ACCENT, a), 2, "lm")
    spaced(draw, (W - 60, 52), "EVO  ·  v0.2.0", font(20, "Mono"), rgba(MUTED, a), 2, "rm")
    y = H - 14
    draw.rectangle((0, y, W, y + 4), fill=rgba((255, 255, 255), 0.12))
    draw.rectangle((0, y, W * global_frame / total, y + 4), fill=rgba(ACCENT, 0.9))
    for c in chapters[1:]:
        x = W * c["frame"] / total
        draw.rectangle((x - 1, y - 3, x + 1, y + 4), fill=rgba(INK, 0.6))


def footage_frame(scene, img, local) -> Image.Image:
    t = local / FPS
    s = shot(scene["shot"])
    d = s.telemetry(scene["start"] + local)
    # The SETTINGS button of Evo's window does not belong in the film.
    ImageDraw.Draw(img).rectangle((0, 0, 72, 28), fill=img.getpixel((90, 40)))
    z = 0.0
    if scene["id"] == "brain":
        say = scene["line_starts"]
        z = smooth((t - say[2] + 0.6) / 0.8) * (1 - smooth((t - say[4] - 0.2) / 0.8))
        img = brain_zoom(img, z)
    img = img.convert("RGBA")
    img.alpha_composite(vignette())
    draw = ImageDraw.Draw(img)
    at = scene["start"] + local
    draw_overlays(draw, img, scene, t, d, local, s.track[max(0, at - 75):at])
    for o in scene["overlays"]:
        if o["k"] == "brain":
            draw_brain(draw, scene, t, d, z)
    return img


def render(scenes, chapters, total, preview=None, every=1):
    target = WORK / ("preview.mp4" if preview else "picture.mp4")
    enc = subprocess.Popen(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
                            "-s", f"{W}x{H}", "-r", str(FPS // every), "-i", "-", "-c:v", "libx264", "-preset", "medium",
                            "-crf", "17", "-pix_fmt", "yuv420p", "-threads", "3", str(target)], stdin=subprocess.PIPE)
    last = None
    for scene in scenes:
        if preview and scene["id"] not in preview:
            last = None
            continue
        frames = shot(scene["shot"]).frames(scene["start"], scene["frames"]) if scene.get("shot") else None
        for local in range(scene["frames"]):
            img = next(frames) if frames else None
            if local % every:
                continue
            t = local / FPS
            if frames:
                out = footage_frame(scene, img.copy(), local)
            else:
                out = card_frame(scene, t).convert("RGBA")
            draw = ImageDraw.Draw(out)
            hud(draw, scene, scene["at"] + local, total, chapters)
            out = out.convert("RGB")
            if scene.get("intro"):
                out = draw_chapter_card(out, ImageDraw.Draw(out), scene["intro"], t)
            if last is not None and local < FADE and scene["id"] != "title":
                out = Image.blend(last, out, smooth((local + 1) / (FADE + 1)))
            enc.stdin.write(out.tobytes())
            if local == scene["frames"] - 1:
                last = out
        if frames:
            frames.close()
        print(f"edit: {scene['id']:8s} {scene['at'] / FPS:6.1f} s  {scene['seconds']:5.1f} s", flush=True)
    enc.stdin.close()
    enc.wait()
    return target


# ---------------------------------------------------------------- sound, texts and the file


def voice_track(scenes, total_seconds, rate=24000):
    track = np.zeros(int(total_seconds * rate) + rate, np.float32)
    lines = []
    for scene in scenes:
        for text, start in zip(scene["lines"], scene["line_starts"]):
            with wave.open(str(line_path(text))) as f:
                assert f.getframerate() == rate
                data = np.frombuffer(f.readframes(f.getnframes()), "<i2").astype(np.float32) / 32768
            at = scene["at"] / FPS + start
            i = int(at * rate)
            track[i:i + len(data)] += data
            lines.append(dict(frame=round(at * FPS), seconds=round(at, 2), slot_seconds=round(len(data) / rate, 2),
                              text=text))
    return track, lines


def write_wav(path, samples, rate):
    data = (np.clip(samples, -1, 1) * 32767).astype("<i2")
    with wave.open(str(path), "wb") as f:
        f.setnchannels(data.shape[1] if data.ndim == 2 else 1)
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(data.tobytes())


def stamp(seconds: float) -> str:
    return f"{int(seconds) // 60}:{int(seconds) % 60:02}"


def srt_time(seconds: float) -> str:
    ms = round(seconds * 1000)
    return f"{ms // 3600000:02}:{ms // 60000 % 60:02}:{ms // 1000 % 60:02},{ms % 1000:03}"


def package(scenes, chapters, total, picture):
    OUTPUT.mkdir(parents=True, exist_ok=True)
    seconds = total / FPS
    voice, lines = voice_track(scenes, seconds)
    cues = [scene["at"] / FPS for scene in scenes if scene.get("intro") or scene["id"] in ("title", "origins", "goal", "answer", "next", "you")]
    score = music.score(seconds, cues, voice, 24000, title_at=scenes[1]["at"] / FPS)
    write_wav(WORK / "mix.wav", score, 24000)
    meta = ";FFMETADATA1\ntitle=" + TITLE + "\nartist=Kinetra\n"
    for k, c in enumerate(chapters):
        end = chapters[k + 1]["frame"] if k + 1 < len(chapters) else total
        meta += f"[CHAPTER]\nTIMEBASE=1/{FPS}\nSTART={c['frame']}\nEND={end}\ntitle={c['title']}\n"
    (WORK / "chapters.txt").write_text(meta)
    video = OUTPUT / "kinetra-lab-tour.mp4"
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(picture), "-i", str(WORK / "mix.wav"),
                    "-f", "ffmetadata", "-i", str(WORK / "chapters.txt"), "-map", "0:v:0", "-map", "1:a:0",
                    "-map_metadata", "2", "-map_chapters", "2", "-metadata:s:a:0", "language=eng", "-c:v", "copy",
                    "-af", "loudnorm=I=-14:LRA=9:TP=-1.5", "-ar", "48000", "-ac", "2", "-c:a", "aac", "-b:a", "192k",
                    "-movflags", "+faststart", "-t", f"{seconds:.3f}", str(video)], check=True)
    srt = []
    for i, line in enumerate(lines, 1):
        srt.append(f"{i}\n{srt_time(line['seconds'])} --> {srt_time(line['seconds'] + line['slot_seconds'])}\n"
                   f"{line['text']}\n")
    (OUTPUT / "kinetra-lab-tour.srt").write_text("\n".join(srt))
    listing = "\n".join(f"{stamp(c['seconds'])} {c['title']}" + (" (for programmers)" if c["audience"] == "programmers"
                                                                  else "") for c in chapters)
    description = (DESCRIPTION_INTRO + "\n\n" + listing + "\n\n" + DESCRIPTION_NOTES + "\n\n"
                   "Try it: download the release, open the launcher, choose EVO, then OPEN WORLD.\n"
                   "Kinetra-Lab: https://github.com/SMB-M87/Kinetra-Lab\n"
                   "Kinetra engine: https://github.com/SMB-M87/Kinetra\n"
                   "Evo's experiments: https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/findings.md\n"
                   "The full v0.1.0 tour: https://youtu.be/ou5pp4i-V_s\n"
                   "Discuss the release: https://github.com/SMB-M87/Kinetra-Lab/discussions\n")
    if len(description) > 5000 or "<" in description or ">" in description.replace("  >  ", ""):
        raise SystemExit(f"edit: the description is {len(description)} characters or has an angle bracket")
    description = description.replace("  >  ", " → ")
    if len(TITLE) > 100:
        raise SystemExit("edit: the title is over 100 characters")
    (OUTPUT / "kinetra-lab-tour-title.txt").write_text(TITLE + "\n")
    (OUTPUT / "kinetra-lab-tour-description.txt").write_text(description)
    transcript = dict(version="v0.2.0", frames_per_second=FPS, frames=total, chapters=chapters, lines=lines,
                      youtube=dict(title=TITLE, description=description))
    (OUTPUT / "kinetra-lab-tour-transcript.json").write_text(json.dumps(transcript, ensure_ascii=False, indent=2) + "\n")
    print(f"edit: {video} ({stamp(seconds)}), {len(chapters)} chapters, description {len(description)} characters")


def chapter_list(scenes):
    out = []
    for scene in scenes:
        if scene.get("chapter"):
            title = CHAPTERS_FOR_LIST[scene["chapter"]]
            out.append(dict(title=title, frame=scene["at"], seconds=round(scene["at"] / FPS, 2),
                            summary=title, audience="programmers" if "programmers" in title else "everyone"))
    return out


def check(scenes):
    """What the voice claims about the footage, checked against the telemetry."""
    by_id = {s["id"]: s for s in scenes}
    first = shot("open").telemetry(0)
    assert first["pop"] == 107 and first["tribes"] == [51, 6, 29, 21], first["tribes"]
    later = shot("later").telemetry(0)
    assert later["pop"] == 117 and later["tribes"] == [0, 0, 20, 97], later["tribes"]
    build = by_id["build"]
    assert build["fire"] > build["start"], "the first fire is not in the build scene"
    learn = by_id["learn"]
    # The grazer on screen when the voice says what it knows.
    knower = shot("knower").telemetry(learn["start"] + round((learn["line_starts"][0] + 1.5) * FPS))
    assert knower["sub"]["know"] == 127, "the grazer of the learn scene does not know every craft"
    assert knower["sub"]["gen"] == 45, "the grazer of the learn scene is not of generation 45"
    brain = shot("brain")
    say = by_id["brain"]["line_starts"]
    for t in (say[1], say[2], say[3], say[4]):
        d = brain.telemetry(round(t * FPS))
        assert d["sel"], f"no creature is selected at {t:.1f} s of the brain scene"
    assert brain.telemetry(round(say[4] * FPS))["lock"], "the camera is not locked when the voice says so"
    hand = shot("hand").telemetry(len(shot("hand")) - 1)
    assert hand["t"]["scattered"] > 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", nargs="*")
    parser.add_argument("--every", type=int, default=1)
    options = parser.parse_args()
    scenes = layout()
    total = sum(s["frames"] for s in scenes)
    chapters = chapter_list(scenes)
    check(scenes)
    print(f"edit: {total / FPS:.1f} s in {len(scenes)} scenes")
    picture = render(scenes, chapters, total, options.preview, options.every)
    if not options.preview and options.every == 1:
        package(scenes, chapters, total, picture)


if __name__ == "__main__":
    main()
