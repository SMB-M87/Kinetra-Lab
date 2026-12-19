from __future__ import annotations

import json
import math
import os
import re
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

import shorts_version  # noqa: E402

import edit as base  # noqa: E402
import music  # noqa: E402
from catalog import REPO as REPO_URL, short as catalog_short  # noqa: E402
from edit import ACCENT, FIRE, INK, MUTED, PANEL, ease, font, rgba, smooth, spaced, text_width, window  # noqa: E402
from speak import line_path  # noqa: E402

W, H, FPS = 1080, 1920, 30
WORK = Path(os.environ["KINETRA_FILM_WORK"])
SAFE_BOTTOM = int(H * 0.8)
SAFE_RIGHT = W - 130
SAFE_LEFT = 60
GAP = base.GAP
FADE = 8
LOUDNESS = -14


def safe(box, what: str) -> None:
    x0, y0, x1, y1 = box
    if y1 > SAFE_BOTTOM or x1 > SAFE_RIGHT or x0 < SAFE_LEFT - 1 or y0 < 0:
        raise SystemExit(f"cut: {what} at {tuple(round(v) for v in box)} leaves the safe zone")



class Footage:
    def __init__(self, name: str):
        self.name = name
        self.path = WORK / f"{name}.mp4"
        self.track = [json.loads(line) for line in (WORK / f"{name}.jsonl").read_text().splitlines()]
        probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                                "stream=width,height", "-of", "csv=p=0", str(self.path)],
                               capture_output=True, text=True, check=True).stdout.strip().split(",")
        self.w, self.h = int(probe[0]), int(probe[1])
        self.evo = "tick" in self.track[0]

    def __len__(self):
        return len(self.track)

    def telemetry(self, frame: int) -> dict:
        return self.track[max(0, min(frame, len(self.track) - 1))]

    def hold_at(self, ticks: int) -> int:
        return next(i for i, d in enumerate(self.track) if d["tick"] >= ticks)

    def frames(self, start: int, count: int, hold: int | None = None):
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
                if self.evo:
                    ImageDraw.Draw(last).rectangle((0, 0, 72, 28), fill=last.getpixel((90, 40)))
            yield last
        proc.stdout.close()
        proc.kill()
        proc.wait()

    def looped(self, start: int, count: int):
        start %= len(self)
        while count > 0:
            n = min(count, len(self) - start)
            yield from self.frames(start, n)
            count -= n
            start = 0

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



def wav_seconds(text: str) -> float:
    with wave.open(str(line_path(text))) as f:
        return f.getnframes() / f.getframerate()


def resolve(value, scene) -> float:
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
        if "cue" in scene:
            assert scene.get("start") == "on" and out, f"{scene['id']}: a cue needs start='on'"
            scene["lead"] = max(0.2, (scene["cue"] - out[-1]["start"] - out[-1]["frames"]) / FPS)
        starts, texts, cursor = [], [], scene.get("lead", 0.4)
        for text in scene["lines"]:
            if isinstance(text, (int, float)):
                cursor += text
                continue
            starts.append(cursor)
            texts.append(text)
            cursor += wav_seconds(text) + GAP
        scene["lines"], scene["line_starts"] = texts, starts
        scene["seconds"] = cursor - GAP + scene.get("tail", 0.4)
        scene["frames"] = round(scene["seconds"] * FPS)
        scene["at"] = round(t * FPS)
        if scene.get("start") == "loop":
            scene["start"] = getattr(script, "LOOP_FRAME", 0) - scene["frames"]
            assert scene["start"] >= 0 or scene.get("panel"), "the loop needs more footage before LOOP_FRAME"
        elif scene.get("start") == "on":
            scene["start"] = out[-1]["start"] + out[-1]["frames"]
        elif scene.get("panel") and "start" not in scene:
            scene["start"] = scene["at"]
        elif scene.get("stack") and "start" not in scene:
            scene["start"] = 0
        t += scene["frames"] / FPS
        out.append(scene)
    for scene in out:
        if scene.get("start") == "last":
            scene["start"] = out[-1]["start"] + out[-1]["frames"]
    return out



CAPTION_FONT = ("Black", True)
CAPTION_SIZE = 66


def fits(text: str) -> bool:
    return text_width(text, font(CAPTION_SIZE, *CAPTION_FONT)) <= SAFE_RIGHT - SAFE_LEFT - 80


def chunks(text: str, limit: int = 24) -> list[str]:
    words, out, current = text.split(), [], ""
    for word in words:
        joined = f"{current} {word}"
        if current and (len(joined) > limit or not fits(joined) or current[-1] in ".?!:,"):
            out.append(current)
            current = word
        else:
            current = f"{current} {word}".strip()
    out = out + [current] if current else out
    for i in range(len(out) - 1, 0, -1):
        if " " not in out[i] and fits(f"{out[i - 1]} {out[i]}") and out[i - 1][-1] not in ".?!:":
            out[i - 1:i + 1] = [f"{out[i - 1]} {out[i]}"]
    return out


def caption_times(scenes) -> list[tuple[float, float, str]]:
    out = []
    for scene in scenes:
        for text, start in zip(scene["lines"], scene["line_starts"]):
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



def draw_hook(draw, script, alpha: float, age: float) -> None:
    if alpha <= 0:
        return
    top, bottom = script.HOOK
    f1, f2 = font(64, "Black", True), font(92, "Black", True)
    y = 250 - 30 * (1 - ease(age / 0.4))
    w = max(text_width(top, f1, 3), text_width(bottom, f2, 2))
    while w > SAFE_RIGHT - SAFE_LEFT - 40 and f2.size > 40:
        f1 = font(f1.size - 2, "Black", True) if text_width(top, f1, 3) > SAFE_RIGHT - SAFE_LEFT - 40 else f1
        f2 = font(f2.size - 4, "Black", True)
        w = max(text_width(top, f1, 3), text_width(bottom, f2, 2))
    box = (SAFE_LEFT, y - 70, SAFE_LEFT + w + 40, y + 150)
    safe(box, "hook")
    draw.rounded_rectangle(box, 26, fill=rgba(PANEL, 0.7 * alpha))
    spaced(draw, (SAFE_LEFT + 20, y - 8), top, f1, rgba(INK, alpha), 3, "lm")
    spaced(draw, (SAFE_LEFT + 20, y + 80), bottom, f2, rgba(FIRE, alpha), 2, "lm")


def draw_lower(draw, alpha: float, age: float) -> None:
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
    y = sy + 110 if sy + 110 + 130 < 1340 else sy - 110 - 122
    tag(draw, sx - 220, max(y, 220), o["text"], o.get("sub"), alpha)


def mmss(seconds: float) -> str:
    return f"{int(seconds // 60)}:{int(seconds % 60):02d}"



def overlay(name: str):
    fn = getattr(SCRIPT, "OVERLAYS", {}).get(name) or globals().get("ov_" + name)
    if fn is None:
        raise SystemExit(f"cut: no overlay '{name}'")
    return fn


def draw_overlays(draw, img, scene, t, d) -> None:
    for o in scene["overlays"]:
        a, b = resolve(o.get("a", 0), scene), resolve(o.get("b", 1e9), scene)
        alpha = window(t, a, b, o.get("fade", 0.35))
        if alpha > 0 or o.get("always"):
            overlay(o["k"])(draw, img, scene, o, t, alpha, t - a, d)


def footage_frame(scene, img, local, d) -> Image.Image:
    t = local / FPS
    img = img.convert("RGBA")
    if img.size != (W, H):
        img = img.resize((W, H), Image.BILINEAR)
    img.alpha_composite(vignette())
    draw_overlays(ImageDraw.Draw(img), img, scene, t, d)
    return img


def ov_hook(draw, img, scene, o, t, alpha, age, d):
    draw_hook(draw, SCRIPT, alpha, age)


def ov_lower(draw, img, scene, o, t, alpha, age, d):
    draw_lower(draw, alpha, age)


def ov_goal(draw, img, scene, o, t, alpha, age, d):
    draw_goal(draw, d, alpha, t)


def ov_tag(draw, img, scene, o, t, alpha, age, d):
    draw_tag_on_subject(draw, d, o, alpha)


def ov_label(draw, img, scene, o, t, alpha, age, d):
    tag(draw, o["x"], o["y"], o["text"], o.get("sub"), alpha, getattr(base, o.get("color", "ACCENT")))


def ov_timer(draw, img, scene, o, t, alpha, age, d):
    seconds = (scene["start"] + t * FPS - o["from"]) / FPS
    if seconds >= 0:
        tag(draw, o["x"], o["y"], o["text"].format(t=mmss(seconds)), o.get("sub"), alpha,
            getattr(base, o.get("color", "RED")))


def ov_header(draw, img, scene, o, t, alpha, age, d):
    spaced(draw, (SAFE_LEFT, 120), o["text"], font(34, "Mono"), rgba(ACCENT, alpha), 5, "lm")
    if o.get("sub"):
        draw.text((SAFE_LEFT, 170), o["sub"], font=font(32, "Medium"), fill=rgba(MUTED, alpha), anchor="lm")


def ov_end(draw, img, scene, o, t, alpha, age, d):
    draw_end(draw, alpha, age)


def draw_end(draw, alpha, age):
    x0, y0 = SAFE_LEFT, 1060
    box = (x0, y0, SAFE_RIGHT, y0 + 220)
    safe(box, "end card")
    draw.rounded_rectangle(box, 22, fill=rgba(PANEL, 0.9 * alpha), outline=rgba(ACCENT, alpha), width=3)
    spaced(draw, (x0 + 34, y0 + 62), "OPEN SOURCE", font(46, "Black", True), rgba(ACCENT, alpha), 5, "lm")
    draw.text((x0 + 34, y0 + 150), REPO_URL, font=font(42, "Mono"), fill=rgba(INK, alpha), anchor="lm")


def stack_hold(scene, name: str) -> int:
    f = footage(name)
    return f.hold_at(scene["hold_tick"]) if scene.get("hold_tick") else len(f) - 1


STACK_Y = (150, 960)


def stack_y() -> tuple[int, int]:
    return getattr(SCRIPT, "STACK_Y", STACK_Y)


def stack_frame(scene, top, bottom, local) -> Image.Image:
    t = local / FPS
    at = scene.get("start", 0) + local
    img = Image.new("RGBA", (W, H), (6, 10, 12, 255))
    push = scene.get("push")
    zoom = 1 + 0.04 * smooth((t - resolve(push, scene)) / 6) if push else 1
    data = []
    ys = stack_y()
    for frame, name, y in ((top, scene["stack"][0], ys[0]), (bottom, scene["stack"][1], ys[1])):
        f = footage(name)
        if zoom > 1:
            cw, ch = f.w / zoom, f.h / zoom
            frame = frame.resize((f.w, f.h), Image.BILINEAR, box=((f.w - cw) / 2, (f.h - ch) / 2,
                                                                  (f.w + cw) / 2, (f.h + ch) / 2))
        frame = frame.convert("RGBA")
        img.paste(frame if f.w == W else frame.resize((W, round(f.h * W / f.w))), (0, y))
        data.append(f.telemetry(min(at, stack_hold(scene, name))))
    draw = ImageDraw.Draw(img)
    draw.rectangle((0, ys[1] - 10, W, ys[1]), fill=rgba(INK, 0.5))
    a = ease(t / 0.4)
    for y, d, panel in zip(ys, data, scene.get("panels", ())):
        draw_panel_label(draw, y, panel, d, a)
    draw_overlays(draw, img, scene, t, data)
    return img


def draw_panel_label(draw, y0, panel, d, alpha):
    color = getattr(base, panel.get("color", "ACCENT"))
    count = panel.get("count")
    box = (SAFE_LEFT, y0 + 24, SAFE_LEFT + 560, y0 + (196 if count else 120))
    safe(box, panel["title"])
    draw.rounded_rectangle(box, 16, fill=rgba(PANEL, 0.84 * alpha))
    draw.rounded_rectangle((box[0], box[1], box[0] + 8, box[3]), 4, fill=rgba(color, alpha))
    spaced(draw, (box[0] + 30, box[1] + 38), panel["title"], font(40, "Black", True), rgba(INK, alpha), 3, "lm")
    draw.text((box[0] + 30, box[1] + 78), panel.get("sub", ""), font=font(26, "Medium"), fill=rgba(MUTED, alpha),
              anchor="lm")
    if count:
        value = str(count(d))
        big = font(64, "Black", True)
        spaced(draw, (box[0] + 30, box[1] + 134), value, big, rgba(color, alpha), 2, "lm")
        draw.text((box[0] + 50 + text_width(value, big, 2), box[1] + 140), panel["unit"], font=font(26, "Bold"),
                  fill=rgba(INK, alpha), anchor="lm")
    if panel.get("clock", True) and "tick" in d:
        cbox = (SAFE_RIGHT - 230, y0 + 24, SAFE_RIGHT, y0 + 84)
        if cbox[3] < SAFE_BOTTOM:
            draw.rounded_rectangle(cbox, 12, fill=rgba(PANEL, 0.8 * alpha))
            spaced(draw, (cbox[0] + 115, cbox[1] + 30), f"SIM {mmss(d['tick'] / 60)}", font(30, "Mono"),
                   rgba(INK, alpha), 2, "mm")


def card(scene, t) -> Image.Image:
    name = "card_" + scene["card"]
    fn = getattr(SCRIPT, "CARDS", {}).get(scene["card"]) or globals().get(name)
    return fn(scene, t)



PANEL_Y = 600


def panel_frame(scene, img, local, d) -> Image.Image:
    t = local / FPS
    f = footage(scene["panel"])
    y = scene.get("panel_y", PANEL_Y)
    back = img.resize((round(f.w * H / f.h), H), Image.BILINEAR).crop((0, 0, W, H)) if f.w * H / f.h >= W else \
        img.resize((W, H), Image.BILINEAR)
    small = back.resize((W // 8, H // 8), Image.BILINEAR).filter(ImageFilter.GaussianBlur(5))
    out = Image.blend(small.resize((W, H), Image.BICUBIC), Image.new("RGB", (W, H), (6, 10, 12)), 0.7).convert("RGBA")
    out.paste(img.convert("RGBA") if f.w == W else img.convert("RGBA").resize((W, round(f.h * W / f.w)),
                                                                             Image.LANCZOS), (0, y))
    draw = ImageDraw.Draw(out)
    draw.rectangle((0, y - 4, W, y - 1), fill=rgba(INK, 0.35))
    draw.rectangle((0, y + round(f.h * W / f.w), W, y + round(f.h * W / f.w) + 3), fill=rgba(INK, 0.35))
    draw_overlays(draw, out, scene, t, d)
    return out


def pictures(scene, only: int | None = None):
    span = range(scene["frames"]) if only is None else [only]
    if scene.get("shot") or scene.get("panel"):
        name = scene.get("shot") or scene["panel"]
        f, start = footage(name), scene.get("start", 0)
        draw = footage_frame if scene.get("shot") else panel_frame
        if only is not None:
            frames = iter([f.still((start + only) % len(f) if scene.get("panel") else start + only)])
        else:
            frames = f.looped(start, scene["frames"]) if scene.get("panel") else f.frames(start, scene["frames"])
        for local in span:
            yield draw(scene, next(frames).copy(), local, f.telemetry((start + local) % len(f)
                                                                       if scene.get("panel") else start + local))
    elif scene.get("stack"):
        names, start = scene["stack"], scene.get("start", 0)
        if only is not None:
            top, bottom = (iter([footage(n).still(min(start + only, stack_hold(scene, n)))]) for n in names)
        else:
            top, bottom = (footage(n).frames(min(start, stack_hold(scene, n)), scene["frames"], stack_hold(scene, n))
                           for n in names)
        for local in span:
            yield stack_frame(scene, next(top), next(bottom), local)
    else:
        for local in span:
            yield card(scene, local / FPS)


def render(scenes, captions, target: Path, cover_at: float, cover: Path) -> None:
    enc = subprocess.Popen(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt",
                            "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset",
                            "medium", "-crf", "17", "-pix_fmt", "yuv420p", "-threads", "3", str(target)],
                           stdin=subprocess.PIPE)
    last = None
    for scene in scenes:
        for local, out in enumerate(pictures(scene)):
            now = (scene["at"] + local) / FPS
            if abs(now - cover_at) < 0.5 / FPS:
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


def measure_loudness(video: Path) -> tuple[float, float]:
    run = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(video), "-map", "0:a:0", "-af",
                          "ebur128=peak=true", "-f", "null", "-"], capture_output=True, text=True, check=True)
    summary = run.stderr[run.stderr.rindex("Summary:"):]
    return (float(re.search(r"I:\s+(-?[\d.]+) LUFS", summary)[1]),
            float(re.search(r"Peak:\s+(-?[\d.]+|-inf) dBFS", summary)[1]))


def package(scenes, picture: Path, out: Path, stem: str) -> None:
    seconds = sum(s["frames"] for s in scenes) / FPS
    voice = voice_track(scenes, seconds)
    cues = [s["at"] / FPS for s in scenes]
    mix = music.score(seconds, cues, voice, 24000, title_at=0.0)
    base.write_wav(WORK / "mix.wav", mix, 24000)
    video = out / f"{stem}.mp4"
    gain = 0.0
    for _ in range(3):
        subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(picture), "-i",
                        str(WORK / "mix.wav"), "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy",
                        "-af", (f"loudnorm=I={LOUDNESS}:LRA=9:TP=-1.5,volume={gain:.2f}dB,"
                               "alimiter=limit=0.794:attack=5:release=50:level=disabled"), "-ar", "48000", "-ac", "2",
                        "-c:a", "aac", "-b:a", "192k", "-metadata:s:a:0", "language=eng", "-movflags", "+faststart",
                        "-t", f"{seconds:.3f}", str(video)], check=True)
        loudness, peak = measure_loudness(video)
        if abs(loudness - LOUDNESS) <= 0.3:
            break
        gain += LOUDNESS - loudness
    assert abs(loudness - LOUDNESS) <= 0.5 and peak <= -1.0, f"{stem}: master at {loudness} LUFS, peak {peak} dBTP"
    print(f"cut: {video} ({seconds:.1f} s)", flush=True)



def quoted_text(path: str) -> str:
    if (REPO / path).is_file():
        return (REPO / path).read_text()
    sys.path.insert(0, str(REPO / "external" / "Kinetra" / "tools"))
    import wiki_publish
    page = wiki_publish.page_name(path)
    shown = subprocess.run(["git", "-C", str(REPO), "show", f"origin/wiki:{page}.md"],
                           capture_output=True, text=True) if page else None
    assert shown and shown.returncode == 0, (
        f"{path} is not on main, and its wiki page {page}.md is not on origin/wiki: run git fetch origin wiki")
    return shown.stdout


def check(script, scenes) -> None:
    for claim in script.CLAIMS:
        if "quote" in claim:
            path, *quotes = claim["quote"]
            text = quoted_text(path)
            for quote in quotes:
                assert quote in text, f"claim '{claim['say']}': {path} no longer says: {quote}"
    seconds = sum(s["seconds"] for s in scenes)
    shortest, longest = getattr(script, "LENGTH", (20, 60))
    assert shortest <= seconds <= longest, f"the short lasts {seconds:.1f} s"
    script.check(sys.modules[__name__], {s["id"]: s for s in scenes})


def measurement() -> dict:
    path = WORK / "measurement.json"
    return json.loads(path.read_text()) if path.exists() else {}


def subject_lives(scene) -> bool:
    f = footage(scene["shot"])
    return all(f.telemetry(scene["start"] + k).get("sub") for k in range(scene["frames"]))


def compose(scene, local, captions) -> Image.Image:
    out = next(pictures(scene, local))
    now = (scene["at"] + local) / FPS
    draw = ImageDraw.Draw(out)
    for a, b, text in captions:
        if a <= now < b:
            draw_caption(draw, text, now - a)
    return out.convert("RGB")


def contact_sheet(scenes, captions, path: Path, per_scene: int = 4) -> None:
    tiles = []
    for scene in scenes:
        row = [compose(scene, round((k + 0.5) * scene["frames"] / per_scene), captions)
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
    sys.modules["cut"] = sys.modules[__name__]
    SCRIPT = shorts_version.script(number)
    entry = catalog_short(number)
    stem = f"{number}-{entry['slug']}"
    scenes = layout(SCRIPT)
    check(SCRIPT, scenes)
    captions = caption_times(scenes)
    if out is None:
        contact_sheet(scenes, captions, WORK / "sheet.png")
        print(f"cut: {WORK / 'sheet.png'}")
        return
    out.mkdir(parents=True, exist_ok=True)
    picture = WORK / "picture.mp4"
    render(scenes, captions, picture, cover_at=getattr(SCRIPT, "COVER_AT", 1.6), cover=out / f"{stem}-cover.png")
    package(scenes, picture, out, stem)


if __name__ == "__main__":
    main()
