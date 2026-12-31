from __future__ import annotations

import math
from functools import lru_cache

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

from .timeline import HEIGHT, WIDTH

SIZE = (WIDTH, HEIGHT)
MIDDLE = (WIDTH / 2, HEIGHT / 2)
FONTS = "/usr/share/fonts/opentype/inter/"
BLACK_FACE, BOLD_FACE = "InterDisplay-Black", "InterDisplay-Bold"
YELLOW, RED, INK, WHITE = (255, 205, 40), (255, 59, 48), (12, 13, 18), (255, 255, 255)
NEUTRAL = (1, 1, 1)
WARMER = (0.22, 0.08, -0.1)
DOT, DOT_STEP, DOTS_FROM, ARC = 6, 26, 40, 0.3


@lru_cache(None)
def font(face: str, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(f"{FONTS}{face}.otf", size)


def blank(colour=(0, 0, 0)) -> Image.Image:
    return Image.new("RGB", SIZE, colour)


@lru_cache(None)
def vignette() -> np.ndarray:
    y, x = np.mgrid[0:HEIGHT, 0:WIDTH]
    away = (x / WIDTH - 0.5) ** 2 * 1.1 + (y / HEIGHT - 0.5) ** 2 * 1.3
    return np.clip(1.08 - away, 0, 1)[..., None]


def grade(image: Image.Image, colour=1.12, contrast=1.1, tint=(1.03, 1.0, 0.96)) -> Image.Image:
    image = ImageEnhance.Contrast(ImageEnhance.Color(image).enhance(colour)).enhance(contrast)
    lit = np.asarray(image, float) * vignette() * np.array(tint)
    return Image.fromarray(np.clip(lit, 0, 255).astype("u1"))


def as_seen(image: Image.Image, warm=0.0) -> Image.Image:
    return grade(image, 1.12, 1.05, tuple(plain + more * warm for plain, more in zip(NEUTRAL, WARMER)))


def rejected(image: Image.Image) -> Image.Image:
    return grade(image, 0.62, 1.16, (0.98, 1.0, 1.03))


def rejected_tile(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    small = ImageEnhance.Color(image.resize(size, Image.LANCZOS)).enhance(0.8)
    return ImageEnhance.Contrast(small).enhance(1.12)


def zoom(image: Image.Image, by: float, centre=(0.5, 0.5)) -> Image.Image:
    width, height = WIDTH / by, HEIGHT / by
    left = min(max(centre[0] * WIDTH - width / 2, 0), WIDTH - width)
    top = min(max(centre[1] * HEIGHT - height / 2, 0), HEIGHT - height)
    return image.resize(SIZE, Image.BICUBIC, box=(left, top, left + width, top + height))


def white_flash(image: Image.Image, share: float) -> Image.Image:
    return Image.blend(image, Image.new("RGB", image.size, WHITE), share)


def spaced(draw: ImageDraw.ImageDraw, words: str, place, face, colour, anchor: str, track: int) -> None:
    width = sum(draw.textlength(letter, face) + track for letter in words) - track
    x = place[0] - {"l": 0, "m": width / 2, "r": width}[anchor[0]]
    for letter in words:
        draw.text((x, place[1]), letter, font=face, fill=colour, anchor="l" + anchor[1])
        x += draw.textlength(letter, face) + track


def shadow_of(layer: Image.Image) -> Image.Image:
    soft = layer.getchannel("A").filter(ImageFilter.GaussianBlur(14)).point(lambda v: int(min(255, v * 1.1) * 0.6))
    shadow = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    shadow.putalpha(soft)
    return shadow


def write(image: Image.Image, words: str, place, face, colour=WHITE, anchor="mm", seen=1.0, track=0) -> None:
    layer = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    colour = (*colour, int(255 * seen))
    if track:
        spaced(draw, words, place, face, colour, anchor, track)
    else:
        draw.text(place, words, font=face, fill=colour, anchor=anchor)
    shadow = shadow_of(layer)
    image.paste(shadow, (0, 4), shadow)
    image.paste(layer, (0, 0), layer)


def popped(age: int, by: float) -> float:
    return 1 + by * (1 - min(1, age / 5)) ** 3


def shout(image: Image.Image, words: str, age: int, place, size: int, colour=WHITE, anchor="mm", pop=0.35) -> None:
    write(image, words, place, font(BLACK_FACE, int(size * popped(age, pop))), colour, anchor)


def hidden(image: Image.Image, words: str, age: int, on_the_right: bool = False) -> None:
    seen = min(1.0, (age + 1) / 5)
    x, anchor = (WIDTH - 64, "rm") if on_the_right else (64, "lm")
    write(image, "HIDDEN", (x, 78), font(BOLD_FACE, 28), anchor=anchor, seen=seen, track=6)
    write(image, words, (x, 130), font(BLACK_FACE, 56), YELLOW, anchor, seen)


def sign(image: Image.Image, words: str, age: int, place: tuple[float, float], size: int) -> None:
    face = font(BLACK_FACE, int(size * popped(age, 0.15)))
    draw = ImageDraw.Draw(image)
    left, top, right, bottom = draw.textbbox(place, words, font=face, anchor="mm")
    draw.rounded_rectangle((left - 20, top - 16, right + 20, bottom + 16), 10, fill=RED)
    draw.text(place, words, font=face, fill=WHITE, anchor="mm")


def pointer(image: Image.Image, tip: tuple[float, float]) -> None:
    shape = ((0, 0), (0, 74), (17, 58), (29, 86), (43, 80), (31, 53), (54, 53))
    points = [(tip[0] + 0.62 * x, tip[1] + 0.62 * y) for x, y in shape]
    draw = ImageDraw.Draw(image)
    draw.polygon(points, fill=WHITE)
    draw.line([*points, points[0]], fill=INK, width=4, joint="curve")


def ringed(image: Image.Image, place: tuple[float, float], radius: float, by: float, seen: float,
           colour=YELLOW) -> None:
    if seen <= 0:
        return
    layer = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    around = (place[0] - radius * by, place[1] - radius * by, place[0] + radius * by, place[1] + radius * by)
    ImageDraw.Draw(layer).ellipse(around, outline=(*colour, round(255 * min(1, seen))), width=7)
    image.paste(layer, (0, 0), layer)


def arc_of_dots(image: Image.Image, begin: tuple[float, float], end: tuple[float, float], colour) -> None:
    draw, far = ImageDraw.Draw(image), math.dist(begin, end)
    for along in range(DOTS_FROM, int(far), DOT_STEP):
        share = along / far
        x, y = (a + (b - a) * share for a, b in zip(begin, end))
        y -= ARC * far * 4 * share * (1 - share)
        draw.ellipse((x - DOT, y - DOT, x + DOT, y + DOT), fill=colour)


def viewfinder(image: Image.Image, label: str, frame: int) -> None:
    draw, edge, arm = ImageDraw.Draw(image), 54, 70
    for x, right in ((edge, 1), (WIDTH - edge, -1)):
        for y, down in ((edge, 1), (HEIGHT - edge, -1)):
            draw.line((x, y, x + right * arm, y), fill=WHITE, width=5)
            draw.line((x, y, x, y + down * arm), fill=WHITE, width=5)
    if frame % 20 < 13:
        draw.ellipse((92, 92, 116, 116), fill=RED)
    write(image, label, (134, 104), font(BOLD_FACE, 34), anchor="lm", track=3)
