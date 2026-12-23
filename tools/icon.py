#!/usr/bin/env python3
"""Draws the icon of the program, a block of grass, from the game's own textures: assets/icon.png and the .ico for Windows."""
import pathlib

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
BLOCKS = ROOT / "assets" / "textures" / "blocks"
GRASS = np.array([0.50, 0.74, 0.32])      # the colour of the land that the texture takes on
SIZE, SMOOTH = 256, 4


def linear(name):
    a = np.asarray(Image.open(BLOCKS / f"{name}.png").convert("RGBA")).astype(float) / 255
    colour = a[..., :3] ** 2.2
    share = a[..., 3:4] if name.startswith("grass") else 0.0
    return colour * ((1 - share) + share * GRASS ** 2.2)


def main():
    n = SIZE * SMOOTH
    y, x = np.mgrid[0:n, 0:n]
    x, y = (x + 0.5) / n * 2 - 1, (y + 0.5) / n * 2 - 1
    out = np.zeros((n, n, 4))
    r, h = 0.86, 0.5                       # half of the width; slope of the edges
    top = -0.93
    # each side as origin, right and down in the picture
    faces = [("grass_block_top", (0, top), (r, r * h), (-r, r * h), 1.12),
             ("grass_block_side", (-r, top + r * h), (r, r * h), (0, 0.98), 0.78),
             ("grass_block_side", (0, top + 2 * r * h), (r, -r * h), (0, 0.98), 0.50)]
    for name, o, u, v, shade in faces:
        det = u[0] * v[1] - u[1] * v[0]
        a = ((x - o[0]) * v[1] - (y - o[1]) * v[0]) / det
        b = (u[0] * (y - o[1]) - u[1] * (x - o[0])) / det
        inside = (a >= 0) & (a < 1) & (b >= 0) & (b < 1)
        picture = linear(name)
        out[inside, :3] = picture[(b[inside] * 16).astype(int), (a[inside] * 16).astype(int)] * shade
        out[inside, 3] = 1
    out = out.reshape(SIZE, SMOOTH, SIZE, SMOOTH, 4).mean((1, 3))
    out[..., :3] = (np.clip(out[..., :3] / np.maximum(out[..., 3:4], 1e-3), 0, 1)) ** (1 / 2.2)
    icon = Image.fromarray((out * 255 + 0.5).astype(np.uint8))
    icon.resize((64, 64), Image.LANCZOS).save(ROOT / "assets" / "icon.png")
    icon.save(ROOT / "cmake" / "windows" / "blockcraft.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])


if __name__ == "__main__":
    main()
