from __future__ import annotations

import math
import random
from functools import lru_cache

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

from .timeline import HEIGHT, WIDTH

SIZE = (WIDTH, HEIGHT)
MIDDLE = (WIDTH / 2, HEIGHT / 2)
FONTS = "/usr/share/fonts/opentype/inter/"
BLACK_FACE, BOLD_FACE = "InterDisplay-Black", "InterDisplay-Bold"
YELLOW, RED, INK, WHITE = (255, 205, 40), (255, 59, 48), (12, 13, 18), (255, 255, 255)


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


def rejected(image: Image.Image) -> Image.Image:
    return grade(image, 0.62, 1.16, (0.98, 1.0, 1.03))


def rejected_tile(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    small = ImageEnhance.Color(image.resize(size, Image.LANCZOS)).enhance(0.8)
    return ImageEnhance.Contrast(small).enhance(1.12)


def zoom(image: Image.Image, by: float, centre=(0.5, 0.5), moved=(0.0, 0.0)) -> Image.Image:
    width, height = WIDTH / by, HEIGHT / by
    left = min(max(centre[0] * WIDTH - width / 2 + moved[0], 0), WIDTH - width)
    top = min(max(centre[1] * HEIGHT - height / 2 + moved[1], 0), HEIGHT - height)
    return image.resize(SIZE, Image.BICUBIC, box=(left, top, left + width, top + height))


def cover(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    by = max(size[0] / image.width, size[1] / image.height)
    grown = image.resize((max(size[0], round(image.width * by)), max(size[1], round(image.height * by))), Image.LANCZOS)
    left, top = (grown.width - size[0]) // 2, (grown.height - size[1]) // 2
    return grown.crop((left, top, left + size[0], top + size[1]))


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


def hidden(image: Image.Image, words: str, age: int) -> None:
    seen = min(1.0, (age + 1) / 5)
    write(image, "HIDDEN", (64, 78), font(BOLD_FACE, 28), anchor="lm", seen=seen, track=6)
    write(image, words, (62, 130), font(BLACK_FACE, 56), YELLOW, "lm", seen)


def card(image: Image.Image, words: str, age: int) -> None:
    draw, face = ImageDraw.Draw(image), font(BLACK_FACE, 96)
    wide, high, edge = draw.textlength(words, font=face) + 80, 150, 64
    left = edge - (1 - min(1, (age + 1) / 4)) ** 2 * 40
    draw.rectangle((left, HEIGHT - edge - high, left + wide, HEIGHT - edge), fill=YELLOW)
    draw.text((left + 40, HEIGHT - edge - high / 2), words, font=face, fill=INK, anchor="lm")


def pointer(image: Image.Image, tip: tuple[float, float]) -> None:
    shape = ((0, 0), (0, 74), (17, 58), (29, 86), (43, 80), (31, 53), (54, 53))
    points = [(tip[0] + 0.62 * x, tip[1] + 0.62 * y) for x, y in shape]
    draw = ImageDraw.Draw(image)
    draw.polygon(points, fill=WHITE)
    draw.line([*points, points[0]], fill=INK, width=4, joint="curve")


def viewfinder(image: Image.Image, label: str, frame: int) -> None:
    draw, edge, arm = ImageDraw.Draw(image), 54, 70
    for x, right in ((edge, 1), (WIDTH - edge, -1)):
        for y, down in ((edge, 1), (HEIGHT - edge, -1)):
            draw.line((x, y, x + right * arm, y), fill=WHITE, width=5)
            draw.line((x, y, x, y + down * arm), fill=WHITE, width=5)
    if frame % 20 < 13:
        draw.ellipse((92, 92, 116, 116), fill=RED)
    write(image, label, (134, 104), font(BOLD_FACE, 34), anchor="lm", track=3)


def shaken(age: int, strength: float, seed: int) -> tuple[float, float]:
    if age < 0 or age > 9:
        return 0.0, 0.0
    chance = random.Random(seed * 7)
    reach = strength * math.exp(-age / 2.6)
    return chance.uniform(-1, 1) * reach, chance.uniform(-1, 1) * reach


def torn(image: Image.Image, seed: int, bands: int, reach: int, colours: int) -> Image.Image:
    rows, chance = np.asarray(image).copy(), random.Random(seed)
    for _ in range(bands):
        top = chance.randrange(HEIGHT - 60)
        height = chance.randrange(8, 60)
        rows[top:top + height] = np.roll(rows[top:top + height], chance.randrange(-reach, reach), 1)
    rows[..., 0] = np.roll(rows[..., 0], colours, 1)
    rows[..., 2] = np.roll(rows[..., 2], -colours, 1)
    return Image.fromarray(rows)
