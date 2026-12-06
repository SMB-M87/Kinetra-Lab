"""The v0.2.0 video's thumbnail, 1280 x 720: the industrial camp, close, with the
hook in large type. Usage: thumbnail.py (after shoot.sh; writes into KINETRA_FILM_OUTPUT)."""
from PIL import Image, ImageDraw

from edit import ACCENT, FIRE, INK, OUTPUT, PANEL, font, nearest_camp, rgba, shot, spaced

W, H = 1920, 1080


def main() -> None:
    # The industrial camp of the ladder scene, which the camera keeps in the middle.
    cold = shot("industry")
    frame = 420
    img = cold.still(frame).convert("RGBA")
    d = cold.telemetry(frame)
    ImageDraw.Draw(img).rectangle((0, 0, 72, 28), fill=img.getpixel((90, 40)))
    # The camp sits right of the text: a closer crop puts its fire near two thirds of the width.
    camp = nearest_camp(d, "fire")
    zoom = 1.7
    cw, ch = W / zoom, H / zoom
    x0 = max(0.0, min(W - cw, camp["p"][0] - 0.68 * cw))
    y0 = max(0.0, min(H - ch, camp["p"][1] - 0.5 * ch))
    img = img.resize((W, H), Image.LANCZOS, box=(x0, y0, x0 + cw, y0 + ch))
    to_screen = lambda p: ((p[0] - x0) * zoom, (p[1] - y0) * zoom)  # noqa: E731
    shift = 0
    d = dict(d, ppu=d["ppu"] * zoom)
    camp = dict(camp, **{k: list(to_screen(camp[k])) for k in ("p", "mine", "kiln") if k in camp})
    shade = Image.new("RGBA", (W, H))
    sd = ImageDraw.Draw(shade)
    for x in range(W):
        sd.line((x, 0, x, H), fill=(6, 10, 12, int(235 * max(0.0, 1 - x / (W * 0.62)) ** 1.3)))
    img.alpha_composite(shade)
    draw = ImageDraw.Draw(img)
    if camp:
        x, y = camp["p"][0] + shift, camp["p"][1]
        r = 2.4 * d["ppu"]
        draw.ellipse((x - r, y - r, x + r, y + r), outline=rgba(FIRE, 1), width=8)
        for key, label, side in (("mine", "MINE", 1), ("kiln", "KILN", -1)):
            if key in camp:
                px, py = camp[key][0] + shift, camp[key][1]
                rr = 1.5 * d["ppu"]
                draw.ellipse((px - rr, py - rr, px + rr, py + rr), outline=rgba(ACCENT, 1), width=7)
                fnt = font(54, "Black", True)
                w = draw.textlength(label, font=fnt) + 50
                bx, by = (px + rr + 20 if side > 0 else px - rr - 20 - w), py - 40
                if bx + w > W - 20:
                    bx = W - 20 - w
                draw.rounded_rectangle((bx, by, bx + w, by + 80), 14, fill=rgba(PANEL, 0.9))
                draw.rounded_rectangle((bx, by, bx + 10, by + 80), 5, fill=rgba(ACCENT, 1))
                draw.text((bx + 28, by + 40), label, font=fnt, fill=rgba(INK, 1), anchor="lm")
    spaced(draw, (90, 250), "NOBODY TAUGHT THEM", font(58, "Mono"), rgba(ACCENT, 1), 6, "lm")
    spaced(draw, (84, 410), "THEY BUILT", font(190, "Black", True), rgba(INK, 1), 4, "lm")
    spaced(draw, (84, 600), "A MINE.", font(190, "Black", True), rgba(FIRE, 1), 4, "lm")
    draw.rounded_rectangle((90, 760, 640, 860), 18, fill=rgba(ACCENT, 1))
    spaced(draw, (120, 810), "AI LIFE  ·  v0.2.0", font(52, "Black", True), rgba((12, 20, 14), 1), 3, "lm")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    img.convert("RGB").resize((1280, 720), Image.LANCZOS).save(OUTPUT / "kinetra-lab-tour-thumbnail.png")


if __name__ == "__main__":
    main()
