#!/usr/bin/env python3
"""Draws the ROG Monitor Tool application icon.

    python3 tools/make-icon.py            # needs Pillow

Writes
    packaging/RogMonitorTool-1024.png        the artwork; the Linux launcher's icon
    packaging/macos/RogMonitorTool.icns      the macOS bundle's
    packaging/windows/RogMonitorTool.ico     the Windows executable's
    packaging/windows/RogMonitorTool-tray.ico  ... and its tray icon, the same
                                             motif only white, on no ground

The motif, in the popup's own look (src/app/PopupStyle): a monitor on the
black ground, the input it shows as the slanted bar in the run of pink
through violet to cyan, and the slash across -- in the macOS icon shape.
The files are committed, so this only needs running when the icon changes.
"""

import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "packaging")

SIZE = 1024
SS = 2                      # supersampling
W = SIZE * SS

GROUND = (8, 7, 13)
PINK = (255, 38, 122)
VIOLET = (146, 58, 255)
CYAN = (34, 211, 255)
WHITE = (255, 255, 255)


def s(v):
    return int(round(v * SS))


def run(width, height):
    """The run of pink through violet to cyan, left to right."""
    strip = Image.new("RGB", (3, 1))
    strip.putdata([PINK, VIOLET, CYAN])
    return strip.resize((width, height), Image.BILINEAR)


def slanted(left, top, right, bottom, slant):
    """A parallelogram leaning right: its top edge `slant` further right."""
    return [(s(left + slant), s(top)), (s(right), s(top)), (s(right - slant), s(bottom)), (s(left), s(bottom))]


def shape(draw_it):
    """A mask the size of the canvas with what `draw_it` draws on it."""
    mask = Image.new("L", (W, W), 0)
    draw_it(ImageDraw.Draw(mask))
    return mask


def glow(canvas, color, cx, cy, radius, strength):
    """A soft light of `color` around (cx, cy), gone `radius` from it."""
    # Pillow's radial gradient runs from 0 at the centre to 255 at the
    # corners, 181 at the middle of an edge: brought to nothing there, or
    # the square it is pasted as shows.
    def falloff(v):
        t = max(0.0, 1.0 - v / 181.0)
        return int(255 * t * t * strength)
    light = Image.radial_gradient("L").point(falloff).resize((s(2 * radius), s(2 * radius)), Image.BICUBIC)
    mask = Image.new("L", (W, W), 0)
    mask.paste(light, (s(cx - radius), s(cy - radius)))
    canvas.paste(Image.new("RGB", (W, W), color), (0, 0), mask)


def scaled(mask, opacity):
    return mask.point(lambda v: int(v * opacity))


# The motif's pieces, as masks -- shared by the coloured artwork and the
# tray's white one, so the two cannot drift apart.

def slash():
    """The slash: a wide faint band, and a thin bright line beside it."""
    band = shape(lambda d: d.polygon(slanted(520, 0, 880, 1024, 300), fill=255))
    line = shape(lambda d: d.polygon(slanted(600, 0, 916, 1024, 300), fill=255))
    line = ImageChops.subtract(line, shape(lambda d: d.polygon(slanted(600, 0, 900, 1024, 300), fill=255)))
    return band, line


def monitor():
    """The monitor: its screen's outline, its stem and its foot."""
    def draw_it(d):
        d.rounded_rectangle([s(226), s(282), s(798), s(650)], radius=s(44), outline=255, width=s(40))
        d.rectangle([s(488), s(650), s(536), s(724)], fill=255)
        d.rounded_rectangle([s(372), s(716), s(652), s(758)], radius=s(21), fill=255)
    return shape(draw_it)


def bar():
    """The input it shows: the slanted bar."""
    return shape(lambda d: d.polygon(slanted(306, 412, 718, 520, 34), fill=255))


def tray_glyph():
    """The motif, only white: Windows lays the tray's icon on the taskbar's
    own ground, so no black square and no colour under it -- the monitor and
    its lit input and the slash, all in white, the bar with a soft light
    round it in place of the run's glow. And grown to fill the tile: the
    artwork keeps a wide margin for the macOS shape, which the tray icon has
    no need of and which leaves the monitor a dot at sixteen pixels."""
    canvas = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    white = Image.new("RGBA", (W, W), (255, 255, 255, 255))

    band, line = slash()
    canvas.paste(white, (0, 0), scaled(band, 0.10))
    canvas.paste(white, (0, 0), scaled(line, 0.55))

    lit = bar()
    canvas.paste(white, (0, 0), scaled(lit.filter(ImageFilter.GaussianBlur(s(34))), 0.35))
    canvas.paste(white, (0, 0), lit)
    canvas.paste(white, (0, 0), monitor())

    # Only the alpha comes down to size: an RGBA resize would mix the
    # transparent ground's black into the white's edges. Grown about the
    # centre first, and cut back to the square it was drawn on -- the slash
    # bleeding past the edges the while, as it does in the artwork.
    grow = 1.3
    alpha = canvas.split()[3]
    big = alpha.resize((int(W * grow), int(W * grow)), Image.LANCZOS)
    off = (int(W * grow) - W) // 2
    alpha = big.crop((off, off, off + W, off + W)).resize((SIZE, SIZE), Image.LANCZOS)

    glyph = Image.new("RGBA", (SIZE, SIZE), (255, 255, 255, 0))
    glyph.putalpha(alpha)
    return glyph


def main():
    canvas = Image.new("RGB", (W, W), GROUND)
    gradient = run(W, W)

    # The light: pink from the top left, cyan from the bottom right.
    glow(canvas, PINK, 190, 170, 700, 0.85)
    glow(canvas, CYAN, 880, 900, 640, 0.60)
    glow(canvas, VIOLET, 512, 470, 520, 0.40)

    band, line = slash()
    canvas.paste(gradient, (0, 0), scaled(band, 0.10))
    canvas.paste(gradient, (0, 0), scaled(line, 0.55))

    outline = monitor()

    # The lit bar, with its light round it.
    lit = bar()
    # The run across the bar, its end colours on to either side for the
    # light that spills past it.
    bar_colors = Image.new("RGB", (W, W), PINK)
    bar_colors.paste(Image.new("RGB", (W - s(718), W), CYAN), (s(718), 0))
    bar_colors.paste(run(s(412), W), (s(306), 0))
    halo = lit.filter(ImageFilter.GaussianBlur(s(34)))
    canvas.paste(bar_colors, (0, 0), scaled(halo, 0.85))
    canvas.paste(bar_colors, (0, 0), lit)

    # The outline over it all, with a shadow under it to lift it.
    shadow = outline.filter(ImageFilter.GaussianBlur(s(14)))
    canvas.paste(Image.new("RGB", (W, W), (0, 0, 0)), (0, 0), scaled(shadow, 0.55))
    canvas.paste(Image.new("RGB", (W, W), WHITE), (0, 0), outline)

    # The macOS icon shape, and a faint edge along it.
    box = [s(100), s(100), s(924), s(924)]
    body = shape(lambda d: d.rounded_rectangle(box, radius=s(185), fill=255))
    edge = shape(lambda d: d.rounded_rectangle(box, radius=s(185), outline=255, width=s(3)))
    canvas.paste(Image.new("RGB", (W, W), WHITE), (0, 0), scaled(edge, 0.16))

    icon = canvas.convert("RGBA")
    icon.putalpha(body)
    icon = icon.resize((SIZE, SIZE), Image.LANCZOS)

    png = os.path.join(OUT, "RogMonitorTool-1024.png")
    icon.save(png)
    print("wrote", os.path.relpath(png, ROOT))

    icns = os.path.join(OUT, "macos", "RogMonitorTool.icns")
    os.makedirs(os.path.dirname(icns), exist_ok=True)
    icon.save(icns, format="ICNS")
    print("wrote", os.path.relpath(icns, ROOT))

    # Windows shows the icon small -- the tray's is 16 to 32 pixels -- and
    # has no shape of its own to put it in: the artwork without the margin
    # the macOS shape keeps round it.
    tight = icon.crop((84, 84, 940, 940))
    ico = os.path.join(OUT, "windows", "RogMonitorTool.ico")
    os.makedirs(os.path.dirname(ico), exist_ok=True)
    tight.save(ico, format="ICO", sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
    print("wrote", os.path.relpath(ico, ROOT))

    # The tray's, from the same crop: the motif only white, so the icon
    # reads as the system's own on the taskbar's dark ground.
    tray = tray_glyph().crop((84, 84, 940, 940))
    tray_ico = os.path.join(OUT, "windows", "RogMonitorTool-tray.ico")
    tray.save(tray_ico, format="ICO", sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
    print("wrote", os.path.relpath(tray_ico, ROOT))


if __name__ == "__main__":
    main()
