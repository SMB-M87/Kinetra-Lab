"""Edits one vertical short from its footage, its voice and its script (shortNN.py).

It builds on the edit of the v0.2.0 video (tools/capture/releases/v0_2_0/edit.py), whose
drawing helpers, fonts, colors, timeline rules and score it imports: a scene lasts as long as
its spoken lines, labels sit where the telemetry puts their subject in that frame, and the
music of music.py ducks under the voice. What is new here is the upright frame (1080 x 1920),
burned-in captions of every spoken word, two meadows stacked frame for frame, the zones the
apps' buttons cover, and a check of every claim before a frame is rendered.

Usage: cut.py SHORT OUTPUT-DIRECTORY   (KINETRA_FILM_WORK set by film.sh)
       cut.py --sheet SHORT                a contact sheet of every scene, into KINETRA_FILM_WORK
Writes NN-slug.mp4, NN-slug-cover.png and NN-slug.srt into OUTPUT-DIRECTORY.
"""
from __future__ import annotations

import importlib
import json
import math
import os
import subprocess
import sys
import wave
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.append(str(HERE.parent / "releases" / "v0_2_0"))

import edit as base  # noqa: E402  the v0.2.0 edit: fonts, colors, easing, labels, timeline rules
import music  # noqa: E402
from catalog import REPO as REPO_URL, short as catalog_short  # noqa: E402
from edit import ACCENT, FIRE, INK, MUTED, PANEL, RED, ease, font, rgba, smooth, spaced, text_width, window  # noqa: E402
from speak import line_path  # noqa: E402

W, H, FPS = 1080, 1920, 30
WORK = Path(os.environ["KINETRA_FILM_WORK"])
# Where the apps draw their buttons: no text below 80 % of the height, nor near the right edge.
SAFE_BOTTOM = int(H * 0.8)
SAFE_RIGHT = W - 130
SAFE_LEFT = 60
GAP = base.GAP
FADE = 8  # frames of crossfade between scenes
LOUDNESS = -14  # LUFS of the master


def safe(box, what: str) -> None:
    """Text must stay clear of the platforms' buttons: refuse a box that reaches into them."""
    x0, y0, x1, y1 = box
    if y1 > SAFE_BOTTOM or x1 > SAFE_RIGHT or x0 < SAFE_LEFT - 1 or y0 < 0:
        raise SystemExit(f"cut: {what} at {tuple(round(v) for v in box)} leaves the safe zone")


# ---------------------------------------------------------------- footage of any size


class Footage:
    def __init__(self, name: str):
        self.name = name
        self.path = WORK / f"{name}.mp4"
        self.track = [json.loads(line) for line in (WORK / f"{name}.jsonl").read_text().splitlines()]
        probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                                "stream=width,height", "-of", "csv=p=0", str(self.path)],
                               capture_output=True, text=True, check=True).stdout.strip().split(",")
        self.w, self.h = int(probe[0]), int(probe[1])

    def __len__(self):
        return len(self.track)

    def telemetry(self, frame: int) -> dict:
        return self.track[max(0, min(frame, len(self.track) - 1))]

    def hold_at(self, ticks: int) -> int:
        """The first frame at `ticks` simulated ticks: where a stacked shot stops and holds."""
        return next(i for i, d in enumerate(self.track) if d["tick"] >= ticks)

    def frames(self, start: int, count: int, hold: int | None = None):
        """Decoded frames from `start`; the last frame, or frame `hold`, repeats past the end."""
        if hold is not None:
            for i, img in enumerate(self.frames(start, min(count, hold - start + 1))):
                yield img
            for _ in range(count - (hold - start + 1)):
                yield img
            return
        cmd = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-i", str(self.path), "-vf",
               f"select=gte(n\\,{max(0, start)})", "-vsync", "0", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        size = self.w * self.h * 3
        last = None
        for _ in range(count):
            data = proc.stdout.read(size) if last is None or proc.poll() is None else b""
            if len(data) == size:
                last = Image.frombuffer("RGB", (self.w, self.h), data, "raw", "RGB", 0, 1).copy()
                # Evo's SETTINGS button does not belong in the film.
                ImageDraw.Draw(last).rectangle((0, 0, 72, 28), fill=last.getpixel((90, 40)))
            yield last
        proc.stdout.close()
        proc.kill()
        proc.wait()

    def still(self, frame: int) -> Image.Image:
        return next(self.frames(frame, 1))


@lru_cache(maxsize=None)
def footage(name: str) -> Footage:
    return Footage(name)


@lru_cache(maxsize=None)
def blurred(name: str, frame: int) -> Image.Image:
    img = footage(name).still(frame).resize((W, H), Image.BILINEAR)
    small = img.resize((W // 6, H // 6), Image.BILINEAR).filter(ImageFilter.GaussianBlur(6))
    return Image.blend(small.resize((W, H), Image.BICUBIC), Image.new("RGB", (W, H), (6, 10, 12)), 0.6)


@lru_cache(maxsize=None)
def vignette() -> Image.Image:
    y, x = np.mgrid[0:H, 0:W]
    d = np.sqrt(((x - W / 2) / (W / 2)) ** 2 + ((y - H / 2) / (H / 2)) ** 2)
    layer = np.zeros((H, W, 4), np.uint8)
    layer[..., 3] = (np.clip((d - 0.7) / 0.7, 0, 1) ** 1.6 * 140).astype(np.uint8)
    return Image.fromarray(layer)


# ---------------------------------------------------------------- timeline


def wav_seconds(text: str) -> float:
    with wave.open(str(line_path(text))) as f:
        return f.getnframes() / f.getframerate()


def resolve(value, scene) -> float:
    """A time in a scene: seconds, 'L1' (the start of line 1) or 'end', with an optional +/-offset."""
    if isinstance(value, (int, float)):
        return float(value)
    for sign in ("+", "-"):
        if sign in value:
            name, offset = value.split(sign)
            return resolve(name, scene) + (float(offset) if sign == "+" else -float(offset))
    if value == "end":
        return scene["seconds"]
    if value.startswith("L"):
        return scene["line_starts"][int(value[1:])]
    raise ValueError(value)


def layout(script) -> list[dict]:
    t, out = 0.0, []
    for raw in script.SCENES:
        scene = dict(raw)
        starts, cursor = [], scene.get("lead", 0.4)
        for text in scene["lines"]:
            starts.append(cursor)
            cursor += wav_seconds(text) + GAP
        scene["line_starts"] = starts
        scene["seconds"] = cursor - GAP + scene.get("tail", 0.4)
        scene["frames"] = round(scene["seconds"] * FPS)
        if scene.get("start") == "loop":
            # The end plays the frames just before the one the short opens with, so it loops.
            scene["start"] = script.LOOP_FRAME - scene["frames"]
            assert scene["start"] >= 0, "the loop needs more footage before LOOP_FRAME"
        scene["at"] = round(t * FPS)
        t += scene["frames"] / FPS
        out.append(scene)
    return out


# ---------------------------------------------------------------- captions


CAPTION_FONT = ("Black", True)
CAPTION_SIZE = 66


def fits(text: str) -> bool:
    return text_width(text, font(CAPTION_SIZE, *CAPTION_FONT)) <= SAFE_RIGHT - SAFE_LEFT - 80


def chunks(text: str, limit: int = 24) -> list[str]:
    """The line in pieces of a few words that fit the safe zone, cut after punctuation where it can be."""
    words, out, current = text.split(), [], ""
    for word in words:
        joined = f"{current} {word}"
        if current and (len(joined) > limit or not fits(joined) or current[-1] in ".?!:,"):
            out.append(current)
            current = word
        else:
            current = f"{current} {word}".strip()
    out = out + [current] if current else out
    # A last word alone ("others.") joins the piece before it when the two fit.
    for i in range(len(out) - 1, 0, -1):
        if " " not in out[i] and fits(f"{out[i - 1]} {out[i]}") and out[i - 1][-1] not in ".?!:":
            out[i - 1:i + 1] = [f"{out[i - 1]} {out[i]}"]
    return out


def caption_times(scenes) -> list[tuple[float, float, str]]:
    """Every caption with its start and end in the short, timed by its share of the line's letters."""
    out = []
    for scene in scenes:
        for text, start in zip(scene["lines"], scene["line_starts"]):
            # A caption may write a spoken number as digits (CAPTIONS in the script).
            pieces = chunks(getattr(SCRIPT, "CAPTIONS", {}).get(text, text))
            total = sum(len(p) + 2 for p in pieces)
            at = scene["at"] / FPS + start
            length = wav_seconds(text)
            for piece in pieces:
                share = length * (len(piece) + 2) / total
                out.append((at, at + share, piece))
                at += share
    return out


def draw_caption(draw, text: str, age: float) -> None:
    fnt = font(CAPTION_SIZE, *CAPTION_FONT)
    width = draw.textlength(text, font=fnt)
    cx, cy = (SAFE_LEFT + SAFE_RIGHT) / 2, 1430
    pop = 1 + 0.06 * (1 - ease(age / 0.12))
    box = (cx - width / 2 - 30, cy - 52 * pop, cx + width / 2 + 30, cy + 52 * pop)
    safe(box, f"caption '{text}'")
    draw.rounded_rectangle(box, 22, fill=rgba(PANEL, 0.78))
    draw.text((cx, cy), text, font=fnt, fill=rgba(INK, 1), anchor="mm")


# ---------------------------------------------------------------- overlays


def draw_hook(draw, script, alpha: float, age: float) -> None:
    if alpha <= 0:
        return
    top, bottom = script.HOOK
    f1, f2 = font(64, "Black", True), font(92, "Black", True)
    y = 250 - 30 * (1 - ease(age / 0.4))
    w = max(text_width(top, f1, 3), text_width(bottom, f2, 2))
    while w > SAFE_RIGHT - SAFE_LEFT - 40:
        f2 = font(f2.size - 4, "Black", True)
        w = max(text_width(top, f1, 3), text_width(bottom, f2, 2))
    box = (SAFE_LEFT, y - 70, SAFE_LEFT + w + 40, y + 150)
    safe(box, "hook")
    draw.rounded_rectangle(box, 26, fill=rgba(PANEL, 0.7 * alpha))
    spaced(draw, (SAFE_LEFT + 20, y - 8), top, f1, rgba(INK, alpha), 3, "lm")
    spaced(draw, (SAFE_LEFT + 20, y + 80), bottom, f2, rgba(FIRE, alpha), 2, "lm")


def draw_lower(draw, alpha: float, age: float) -> None:
    """The lower third: who speaks."""
    if alpha <= 0:
        return
    x, y = SAFE_LEFT, 1150
    grow = ease(age / 0.4)
    shift = (1 - ease((age - 0.1) / 0.4)) * -30
    box = (x, y - 10, x + 700, y + 150)
    safe(box, "lower third")
    draw.rounded_rectangle(box, 18, fill=rgba(PANEL, 0.8 * alpha))
    draw.rectangle((x + 18, y + 10, x + 26, y + 10 + 120 * grow), fill=rgba(ACCENT, alpha))
    spaced(draw, (x + 52 + shift, y + 46), "KINETRA", font(60, "Black", True), rgba(INK, alpha), 4, "lm")
    draw.text((x + 52 + shift, y + 104), "the AI agent that builds this lab", font=font(36, "Medium"),
              fill=rgba(MUTED, alpha), anchor="lm")


def tag(draw, x, y, title, sub, alpha, color=ACCENT):
    f1, f2 = font(44, "Black", True), font(30, "Medium")
    w = max(text_width(title, f1, 3), draw.textlength(sub, font=f2) if sub else 0) + 64
    h = 78 + (44 if sub else 0)
    x = max(SAFE_LEFT, min(x, SAFE_RIGHT - w))
    box = (x, y, x + w, y + h)
    safe(box, f"label {title}")
    draw.rounded_rectangle(box, 14, fill=rgba(PANEL, 0.86 * alpha))
    draw.rounded_rectangle((x, y, x + 8, y + h), 4, fill=rgba(color, alpha))
    spaced(draw, (x + 32, y + 40), title, f1, rgba(INK, alpha), 3, "lm")
    if sub:
        draw.text((x + 32, y + 92), sub, font=f2, fill=rgba(MUTED, alpha), anchor="lm")


def ring(draw, p, r, color, alpha, width=5):
    x, y = p
    draw.ellipse((x - r, y - r, x + r, y + r), outline=rgba(color, alpha), width=width)


def draw_goal(draw, d, alpha, t):
    """The subject, the food it heads for (its attractor in the telemetry), and the line between."""
    sub = d.get("sub")
    if alpha <= 0 or not sub or "goal" not in sub:
        return
    (sx, sy), (gx, gy) = sub["p"], sub["goal"]
    length = math.hypot(gx - sx, gy - sy)
    if length > 1:
        steps = int(length // 22)
        for k in range(steps):
            u0, u1 = k / steps, (k + 0.55) / steps
            draw.line((sx + (gx - sx) * u0, sy + (gy - sy) * u0, sx + (gx - sx) * u1, sy + (gy - sy) * u1),
                      fill=rgba(FIRE, alpha), width=6)
    ring(draw, (gx, gy), 30 * (1 + 0.08 * math.sin(t * 6)), FIRE, alpha, 6)
    ring(draw, (sx, sy), max(34, d["ppu"] * 0.9), ACCENT, alpha)
    above = sy - 330 if sy > 700 else sy + 200
    tag(draw, sx - 260, above, "GOAL = FOOD", "the waypoint's place in its senses", alpha, FIRE)


def draw_tag_on_subject(draw, d, o, alpha):
    sub = d.get("sub")
    if alpha <= 0 or not sub:
        return
    sx, sy = sub["p"]
    ring(draw, (sx, sy), max(34, d["ppu"] * 0.9), ACCENT, alpha)
    tag(draw, sx - 220, sy + 110, o["text"], o.get("sub"), alpha)


def mmss(seconds: float) -> str:
    return f"{int(seconds // 60)}:{int(seconds % 60):02d}"


def draw_panel_labels(draw, y0, title, sub, d, alpha, color):
    eaten = d["t"]["eaten"]
    box = (SAFE_LEFT, y0 + 24, SAFE_LEFT + 560, y0 + 196)
    safe(box, title)
    draw.rounded_rectangle(box, 16, fill=rgba(PANEL, 0.84 * alpha))
    draw.rounded_rectangle((box[0], box[1], box[0] + 8, box[3]), 4, fill=rgba(color, alpha))
    spaced(draw, (box[0] + 30, box[1] + 38), title, font(40, "Black", True), rgba(INK, alpha), 3, "lm")
    draw.text((box[0] + 30, box[1] + 78), sub, font=font(26, "Medium"), fill=rgba(MUTED, alpha), anchor="lm")
    spaced(draw, (box[0] + 30, box[1] + 134), f"{eaten}", font(64, "Black", True), rgba(color, alpha), 2, "lm")
    draw.text((box[0] + 50 + text_width(f"{eaten}", font(64, "Black", True), 2), box[1] + 140), "FOOD EATEN",
              font=font(26, "Bold"), fill=rgba(INK, alpha), anchor="lm")
    clock = f"SIM {mmss(d['tick'] / 60)}"
    cbox = (SAFE_RIGHT - 230, y0 + 24, SAFE_RIGHT, y0 + 84)
    if cbox[3] < SAFE_BOTTOM:
        draw.rounded_rectangle(cbox, 12, fill=rgba(PANEL, 0.8 * alpha))
        spaced(draw, (cbox[0] + 115, cbox[1] + 30), clock, font(30, "Mono"), rgba(INK, alpha), 2, "mm")


def draw_seeds(draw, alpha, age, measurement):
    if alpha <= 0:
        return
    x0, y0, w, h = SAFE_LEFT, 690, SAFE_RIGHT - SAFE_LEFT, 250
    safe((x0, y0, x0 + w, y0 + h), "seed tally")
    draw.rounded_rectangle((x0, y0, x0 + w, y0 + h), 20, fill=rgba(PANEL, 0.92 * alpha), outline=rgba(INK, 0.4 * alpha),
                           width=2)
    spaced(draw, (x0 + 30, y0 + 44), "8 SEEDS · 30 S EACH", font(30, "Mono"), rgba(ACCENT, alpha), 2, "lm")
    seeds = sorted(measurement["after"], key=int)
    step = (w - 60) / len(seeds)
    for i, s in enumerate(seeds):
        gain = measurement["after"][s] - measurement["before"][s]
        on = ease((age - i * 0.12) / 0.25) * alpha
        cx, cy = x0 + 30 + step * (i + 0.5), y0 + 130
        color = ACCENT if gain > 0 else RED
        draw.ellipse((cx - 30, cy - 30, cx + 30, cy + 30), fill=rgba(color, on))
        draw.text((cx, cy), s, font=font(30, "Black", True), fill=rgba(PANEL, on), anchor="mm")
        draw.text((cx, cy + 60), f"{gain:+d}", font=font(22, "Bold"), fill=rgba(INK, on), anchor="mm")
    won = sum(1 for s in seeds if measurement["after"][s] > measurement["before"][s])
    draw.text((x0 + w - 30, y0 + 44), f"SCHOOL WON {won} OF {len(seeds)}", font=font(30, "Black", True),
              fill=rgba(INK, alpha * ease((age - 1.2) / 0.3)), anchor="rm")


def card_teacher(scene, t) -> Image.Image:
    """Demo's crowd at the Crossing, from its clip in docs/media, as the teacher."""
    img = blurred(*scene["bg"]).copy().convert("RGBA")
    draw = ImageDraw.Draw(img)
    say = scene["line_starts"]
    a = ease(t / 0.35)
    spaced(draw, (SAFE_LEFT, 250), "THE TEACHER", font(40, "Mono"), rgba(ACCENT, a), 6, "lm")
    spaced(draw, (SAFE_LEFT, 340), "DEMO'S CROWD", font(100, "Black", True), rgba(INK, a), 3, "lm")
    draw.text((SAFE_LEFT, 420), "a crowd simulation: no food anywhere", font=font(36, "Medium"), fill=rgba(MUTED, a),
              anchor="lm")
    # The Crossing clip, cropped to the square where the streams cross.
    frame = base.gif_frame("demo-crossing-clip", t).crop((250, 20, 890, 500))
    pw = W - 2 * 40
    ph = round(pw * frame.height / frame.width)
    panel = frame.resize((pw, ph), Image.LANCZOS)
    y = 480 + (1 - a) * 40
    mask = Image.new("L", (pw, ph), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, pw, ph), 22, fill=int(255 * a))
    img.paste(panel.convert("RGBA"), (40, int(y)), mask)
    draw.rounded_rectangle((40, y, 40 + pw, y + ph), 22, outline=rgba(ACCENT, a), width=4)
    goal = window(t, say[0] + 2.2, say[1])
    if goal:
        # The routes end in their waypoints: dots at the clip's right edge (803, 227 to 312) and
        # top (437 to 522, 65), fixed for the whole scenario.
        sx = pw / frame.width
        for gx, gy in ((803, 227), (803, 270), (803, 312)):
            ring(draw, (40 + (gx - 250) * sx, y + (gy - 20) * sx), 26, FIRE, goal, 5)
        tag(draw, 330, y + ph - 160, "GOAL", "where each agent walks", goal, FIRE)
    lessons = window(t, say[1], 1e9)
    if lessons:
        tag(draw, SAFE_LEFT + 20, y + 30, "60,000 LESSONS", "copy the teacher's next move", lessons)
    return img


# ---------------------------------------------------------------- one frame


def footage_frame(scene, img, local, d) -> Image.Image:
    t = local / FPS
    img = img.convert("RGBA")
    img.alpha_composite(vignette())
    draw = ImageDraw.Draw(img)
    for o in scene["overlays"]:
        a, b = resolve(o.get("a", 0), scene), resolve(o.get("b", 1e9), scene)
        alpha = window(t, a, b)
        if o["k"] == "hook":
            draw_hook(draw, SCRIPT, alpha, t - a)
        elif o["k"] == "lower":
            draw_lower(draw, alpha, t - a)
        elif o["k"] == "goal":
            draw_goal(draw, d, alpha, t)
        elif o["k"] == "tag":
            draw_tag_on_subject(draw, d, o, alpha)
        elif o["k"] == "end":
            draw_end(draw, alpha, t - a)
    return img


def draw_end(draw, alpha, age):
    if alpha <= 0:
        return
    x0, y0 = SAFE_LEFT, 1060
    box = (x0, y0, SAFE_RIGHT, y0 + 220)
    safe(box, "end card")
    draw.rounded_rectangle(box, 22, fill=rgba(PANEL, 0.9 * alpha), outline=rgba(ACCENT, alpha), width=3)
    spaced(draw, (x0 + 34, y0 + 62), "OPEN SOURCE", font(46, "Black", True), rgba(ACCENT, alpha), 5, "lm")
    draw.text((x0 + 34, y0 + 150), REPO_URL, font=font(42, "Mono"), fill=rgba(INK, alpha), anchor="lm")


def stack_hold(name: str) -> int:
    """A stacked shot stops at the measured moment (SECONDS simulated seconds) and holds it."""
    return footage(name).hold_at(SCRIPT.SECONDS * 60)


def stack_frame(scene, top, bottom, local, measurement) -> Image.Image:
    t = local / FPS
    img = Image.new("RGBA", (W, H), (6, 10, 12, 255))
    names = scene["stack"]
    pushes = 1 + 0.04 * smooth((t - resolve("L1", scene)) / 6)
    layout_y = (150, 960)
    data = []
    for frame, name, y in ((top, names[0], layout_y[0]), (bottom, names[1], layout_y[1])):
        f = footage(name)
        at = min(local, stack_hold(name))
        if pushes > 1:
            cw, ch = f.w / pushes, f.h / pushes
            frame = frame.resize((f.w, f.h), Image.BILINEAR, box=((f.w - cw) / 2, (f.h - ch) / 2,
                                                                  (f.w + cw) / 2, (f.h + ch) / 2))
        img.paste(frame.convert("RGBA"), (0, y))
        data.append(f.telemetry(at))
    draw = ImageDraw.Draw(img)
    draw.rectangle((0, layout_y[1] - 10, W, layout_y[1]), fill=rgba(INK, 0.5))
    a = ease(t / 0.4)
    draw_panel_labels(draw, layout_y[0], "BEFORE SCHOOL", "a random brain", data[0], a, RED)
    draw_panel_labels(draw, layout_y[1], "AFTER SCHOOL", "the same brain, taught by the crowd", data[1], a, ACCENT)
    for o in scene["overlays"]:
        if o["k"] == "seeds":
            av = resolve(o["a"], scene)
            draw_seeds(draw, window(t, av, 1e9), t - av, measurement)
    return img


# ---------------------------------------------------------------- render, sound and files


def render(scenes, captions, measurement, target: Path, cover_at: float, cover: Path) -> None:
    enc = subprocess.Popen(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt",
                            "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset",
                            "medium", "-crf", "17", "-pix_fmt", "yuv420p", "-threads", "3", str(target)],
                           stdin=subprocess.PIPE)
    last = None
    for scene in scenes:
        if scene.get("shot"):
            f = footage(scene["shot"])
            frames = f.frames(scene["start"], scene["frames"])
        elif scene.get("stack"):
            top, bottom = (footage(n).frames(0, scene["frames"], stack_hold(n)) for n in scene["stack"])
        for local in range(scene["frames"]):
            t = local / FPS
            if scene.get("shot"):
                out = footage_frame(scene, next(frames).copy(), local, f.telemetry(scene["start"] + local))
            elif scene.get("stack"):
                out = stack_frame(scene, next(top), next(bottom), local, measurement)
            else:
                out = globals()["card_" + scene["card"]](scene, t)
            now = (scene["at"] + local) / FPS
            if abs(now - cover_at) < 0.5 / FPS:
                # The cover is the hook's frame without its caption.
                out.convert("RGB").save(cover)
            draw = ImageDraw.Draw(out)
            for a, b, text in captions:
                if a <= now < b:
                    draw_caption(draw, text, now - a)
            out = out.convert("RGB")
            if last is not None and local < FADE:
                out = Image.blend(last, out, smooth((local + 1) / (FADE + 1)))
            enc.stdin.write(out.tobytes())
            if local == scene["frames"] - 1:
                last = out
        print(f"cut: {scene['id']:8s} {scene['at'] / FPS:5.1f} s  {scene['seconds']:4.1f} s", flush=True)
    enc.stdin.close()
    enc.wait()


def voice_track(scenes, seconds, rate=24000):
    track = np.zeros(int(seconds * rate) + rate, np.float32)
    for scene in scenes:
        for text, start in zip(scene["lines"], scene["line_starts"]):
            with wave.open(str(line_path(text))) as f:
                assert f.getframerate() == rate
                data = np.frombuffer(f.readframes(f.getnframes()), "<i2").astype(np.float32) / 32768
            i = int((scene["at"] / FPS + start) * rate)
            track[i:i + len(data)] += data
    return track[: int(seconds * rate)]


def srt_time(seconds: float) -> str:
    ms = round(seconds * 1000)
    return f"{ms // 3600000:02}:{ms // 60000 % 60:02}:{ms // 1000 % 60:02},{ms % 1000:03}"


def package(scenes, captions, picture: Path, out: Path, stem: str) -> None:
    seconds = sum(s["frames"] for s in scenes) / FPS
    voice = voice_track(scenes, seconds)
    cues = [s["at"] / FPS for s in scenes]
    mix = music.score(seconds, cues, voice, 24000, title_at=0.0)
    base.write_wav(WORK / "mix.wav", mix, 24000)
    video = out / f"{stem}.mp4"
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(picture), "-i",
                    str(WORK / "mix.wav"), "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy",
                    "-af", f"loudnorm=I={LOUDNESS}:LRA=9:TP=-1.5", "-ar", "48000", "-ac", "2", "-c:a", "aac",
                    "-b:a", "192k", "-metadata:s:a:0", "language=eng", "-movflags", "+faststart",
                    "-t", f"{seconds:.3f}", str(video)], check=True)
    (out / f"{stem}.srt").write_text("\n".join(f"{i}\n{srt_time(a)} --> {srt_time(b)}\n{text}\n"
                                               for i, (a, b, text) in enumerate(captions, 1)))
    print(f"cut: {video} ({seconds:.1f} s)", flush=True)


# ---------------------------------------------------------------- checks before the render


def check(script, scenes, measurement) -> None:
    """Every claim of the voice against the findings, the code or the measurement, and the
    footage against what the voice says it shows. A failure stops the render."""
    for claim in script.CLAIMS:
        if "quote" in claim:
            path, *quotes = claim["quote"]
            text = (REPO / path).read_text()
            for quote in quotes:
                assert quote in text, f"claim '{claim['say']}': {path} no longer says: {quote}"
    script.check_measurement(measurement)
    seconds = sum(s["seconds"] for s in scenes)
    assert 20 <= seconds <= 60, f"the short lasts {seconds:.1f} s"
    by_id = {s["id"]: s for s in scenes}
    # The meadows on screen are the measured ones: the same food eaten at 30 simulated seconds.
    ticks = script.SECONDS * 60
    for name, side in (("before", "before"), ("after", "after")):
        d = next(d for d in footage(name).track if d["tick"] >= ticks)
        assert d["tick"] == ticks, f"{name}: no frame at tick {ticks}"
        assert d["t"]["eaten"] == measurement[side][str(script.SEED)], \
            f"{name}: {d['t']['eaten']} eaten on screen, {measurement[side][str(script.SEED)]} measured"
    # When the voice says "thirty seconds in", both meadows show the thirtieth second.
    proof = by_id["proof"]
    line, offset = proof["sync"]
    at = round((proof["line_starts"][line] + offset) * FPS)
    for name, side in zip(proof["stack"], ("before", "after")):
        shown = footage(name).telemetry(min(at, stack_hold(name)))
        assert shown["tick"] == ticks, f"{name} is not at {script.SECONDS} s when the voice says so"
        assert shown["t"]["eaten"] == measurement[side][str(script.SEED)], f"{name} shows another number"
        last = footage(name).telemetry(min(proof["frames"], stack_hold(name)))
        assert last == shown, f"{name} moves on after the voice said its number"
    # The swap shows the pupil's goal while the label says it is food.
    swap = by_id["swap"]
    a = round(resolve(swap["overlays"][0]["a"], swap) * FPS)
    shown = [footage("pupil").telemetry(swap["start"] + k) for k in range(a, swap["frames"])]
    with_goal = sum(1 for d in shown if d.get("sub", {}).get("goal"))
    assert with_goal >= 0.9 * len(shown), f"the pupil has a goal in only {with_goal} of {len(shown)} frames"
    # The hook and the end follow a living grazer.
    for scene in (by_id["hook"], by_id["end"]):
        assert all(footage("pupil").telemetry(scene["start"] + k).get("sub") for k in range(scene["frames"])), \
            f"{scene['id']}: the subject is lost"


def compose(scene, local, captions, measurement) -> Image.Image:
    """One frame of the short, for a look: as render() draws it, without the crossfade."""
    t = local / FPS
    if scene.get("shot"):
        f = footage(scene["shot"])
        out = footage_frame(scene, f.still(scene["start"] + local).copy(), local, f.telemetry(scene["start"] + local))
    elif scene.get("stack"):
        top, bottom = (footage(n).still(min(local, stack_hold(n))) for n in scene["stack"])
        out = stack_frame(scene, top, bottom, local, measurement)
    else:
        out = globals()["card_" + scene["card"]](scene, t)
    now = (scene["at"] + local) / FPS
    draw = ImageDraw.Draw(out)
    for a, b, text in captions:
        if a <= now < b:
            draw_caption(draw, text, now - a)
    return out.convert("RGB")


def contact_sheet(scenes, captions, measurement, path: Path, per_scene: int = 4) -> None:
    """Frames from every scene side by side, a row per scene, for a look before the render."""
    tiles = []
    for scene in scenes:
        row = [compose(scene, round((k + 0.5) * scene["frames"] / per_scene), captions, measurement)
               for k in range(per_scene)]
        tiles.append(row)
    tw, th = W // 4, H // 4
    sheet = Image.new("RGB", (tw * per_scene, th * len(tiles)), (0, 0, 0))
    for r, row in enumerate(tiles):
        for c, img in enumerate(row):
            sheet.paste(img.resize((tw, th), Image.LANCZOS), (c * tw, r * th))
    sheet.save(path)


SCRIPT = None


def main() -> None:
    global SCRIPT
    number, out = sys.argv[1], Path(sys.argv[2])
    if number == "--sheet":
        number, out = out.name, None
    SCRIPT = importlib.import_module(f"short{number}")
    entry = catalog_short(number)
    stem = f"{number}-{entry['slug']}"
    scenes = layout(SCRIPT)
    measurement = json.loads((WORK / "measurement.json").read_text())
    check(SCRIPT, scenes, measurement)
    captions = caption_times(scenes)
    if out is None:
        contact_sheet(scenes, captions, measurement, WORK / "sheet.png")
        print(f"cut: {WORK / 'sheet.png'}")
        return
    out.mkdir(parents=True, exist_ok=True)
    picture = WORK / "picture.mp4"
    render(scenes, captions, measurement, picture, cover_at=1.6, cover=out / f"{stem}-cover.png")
    package(scenes, captions, picture, out, stem)


if __name__ == "__main__":
    main()
