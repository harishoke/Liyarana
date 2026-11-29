"""Draws the Liyarana app mark and exports it as PNG and ICO.

The mark is the Sinhala letter la (U+0DBD) in white on a rounded square, with a
caret to its right: a letter and the place it is being typed into. Everything is
geometry plus one glyph, so the output does not depend on installed icon themes.

    python assets/brand/make_icons.py
"""

import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 1024
INK_TOP = (79, 70, 229)      # indigo
INK_BOTTOM = (6, 182, 212)   # cyan
LETTER = "\u0dbd"            # Sinhala letter la
FONT_CANDIDATES = [
    r"C:\Windows\Fonts\NirmalaB.ttf",
    r"C:\Windows\Fonts\Nirmala.ttf",
    r"C:\Windows\Fonts\FM-MalithiUW46.ttf",
]


def diagonal_gradient(size, top, bottom):
    image = Image.new("RGB", (size, size))
    pixels = image.load()
    for y in range(size):
        for x in range(size):
            t = (x + y) / (2 * (size - 1))
            pixels[x, y] = (
                round(top[0] + (bottom[0] - top[0]) * t),
                round(top[1] + (bottom[1] - top[1]) * t),
                round(top[2] + (bottom[2] - top[2]) * t),
            )
    return image


def load_font(pixels):
    for path in FONT_CANDIDATES:
        if os.path.exists(path):
            return ImageFont.truetype(path, pixels)
    raise SystemExit("no Sinhala font found; install Nirmala UI or Malithi")


def rounded_mask(size, radius):
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size - 1, size - 1], radius=radius, fill=255)
    return mask


def draw_mark(size=SIZE):
    radius = round(size * 0.225)
    body = diagonal_gradient(size, INK_TOP, INK_BOTTOM).convert("RGBA")
    body.putalpha(rounded_mask(size, radius))

    # A soft light from the top left keeps the square from reading as flat.
    glow = Image.new("L", (size, size), 0)
    ImageDraw.Draw(glow).ellipse(
        [-size * 0.35, -size * 0.55, size * 0.85, size * 0.55], fill=90
    )
    glow = glow.filter(ImageFilter.GaussianBlur(size * 0.14))
    body = Image.composite(Image.new("RGBA", (size, size), (255, 255, 255, 255)), body, glow.point(lambda v: v // 3))

    draw = ImageDraw.Draw(body, "RGBA")
    font = load_font(round(size * 0.46))
    left, top, right, bottom = draw.textbbox((0, 0), LETTER, font=font)
    glyph_w, glyph_h = right - left, bottom - top
    gap = size * 0.045
    caret_w = size * 0.028
    group_w = glyph_w + gap + caret_w

    x = (size - group_w) / 2 - left
    y = (size - glyph_h) / 2 - top
    draw.text((x, y), LETTER, font=font, fill=(255, 255, 255, 255))

    caret_x = x + left + glyph_w + gap
    caret_h = glyph_h * 0.58
    caret_y = y + top + (glyph_h - caret_h) / 2
    draw.rounded_rectangle(
        [caret_x, caret_y, caret_x + caret_w, caret_y + caret_h],
        radius=caret_w / 2,
        fill=(255, 255, 255, 240),
    )
    return body


def main():
    mark = draw_mark()
    mark.save(os.path.join(HERE, "liyarana-1024.png"))

    for edge in (512, 256, 128, 64):
        mark.resize((edge, edge), Image.LANCZOS).save(
            os.path.join(HERE, f"liyarana-{edge}.png")
        )

    icon_sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    mark.resize((256, 256), Image.LANCZOS).save(
        os.path.join(HERE, "liyarana.ico"), format="ICO", sizes=icon_sizes
    )
    print("wrote icons to", HERE)


if __name__ == "__main__":
    main()
