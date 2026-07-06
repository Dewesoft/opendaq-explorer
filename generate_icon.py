#!/usr/bin/env python3
"""Generate app.ico for openDAQ Explorer.
Draws a stepped DAQ waveform (sampled/digitised signal) in orange on a dark
rounded background, at 16x16 / 32x32 / 48x48 / 64x64 / 256x256.
Requires Pillow (available in radioconda).
"""
import os, sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "app.ico")

try:
    from PIL import Image, ImageDraw
except ImportError as e:
    sys.stderr.write(f"Pillow not available ({e}) — app.ico not generated\n")
    sys.exit(1)


def make_frame(size: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d   = ImageDraw.Draw(img)
    s   = size / 64.0

    # ── Dark rounded background ──────────────────────────────────────────
    r = max(2, round(9 * s))
    d.rounded_rectangle(
        [0, 0, size - 1, size - 1], radius=r,
        fill=(0x1A, 0x1A, 0x1A, 255),
        outline=(0xF9, 0x73, 0x16, 70),
    )

    # ── Subtle grid ──────────────────────────────────────────────────────
    if size >= 32:
        step = max(4, round(16 * s))
        for x in range(step, size, step):
            d.line([(x, round(6*s)), (x, round(58*s))],
                   fill=(0x33, 0x33, 0x33, 255), width=1)
        for y in range(step, size, step):
            d.line([(round(6*s), y), (round(58*s), y)],
                   fill=(0x33, 0x33, 0x33, 255), width=1)

    # ── Stepped DAQ waveform ─────────────────────────────────────────────
    # Original coords in 64×64 space; represents a sampled/held digital signal
    raw = [
        ( 7, 44), (15, 44), (15, 22), (23, 22), (23, 38),
        (31, 38), (31, 16), (39, 16), (39, 30),
        (47, 30), (47, 20), (57, 20),
    ]
    pts = [(round(x * s), round(y * s)) for x, y in raw]
    lw  = max(1, round(2.5 * s))

    for i in range(len(pts) - 1):
        d.line([pts[i], pts[i + 1]], fill=(0xF9, 0x73, 0x16, 255), width=lw)

    # ── Sample dots at every even vertex (= sample instant) ──────────────
    if size >= 24:
        dr = max(1, round(2.3 * s))
        for i in range(0, len(pts), 2):
            x, y = pts[i]
            d.ellipse([x - dr, y - dr, x + dr, y + dr],
                      fill=(0xF9, 0x73, 0x16, 255))

    return img


try:
    sizes  = [256, 64, 48, 32, 16]
    frames = [make_frame(s) for s in sizes]
    frames[0].save(
        OUT, format="ICO",
        sizes=[(s, s) for s in sizes],
        append_images=frames[1:],
    )
    print(f"Icon generated: {OUT}")
except Exception as e:
    sys.stderr.write(f"Icon generation error: {e}\n")
    sys.exit(1)
