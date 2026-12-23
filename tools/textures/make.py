#!/usr/bin/env python3
"""Builds assets/textures from scratch.

  python tools/textures/make.py                 everything
  python tools/textures/make.py stone oak_log   only these
  python tools/textures/make.py --sheet out.png stone dirt ...   contact sheet: colour, normal, specular, lit
"""
import pathlib
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import core  # noqa: E402
import building, creatures, ground, items, plants, rock, wood  # noqa: E402,F401

OUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "textures"


def build(name):
    return core.bake(core.TEXTURES[name](name))


def lit(c, n, s, angle=-2.2):
    """the texture under a low sun, for judging relief and gloss"""
    nx, ny = n[..., 0] / 127.5 - 1, n[..., 1] / 127.5 - 1
    nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
    l = np.array([np.cos(angle), np.sin(angle), 1.0])
    l /= np.linalg.norm(l)
    h = l + np.array([0, 0, 1.0])
    h /= np.linalg.norm(h)
    diffuse = np.clip(nx * l[0] + ny * l[1] + nz * l[2], 0, 1)
    rough = (1 - s[..., 0] / 255.0) ** 2
    a2 = np.maximum(rough ** 2, 2e-3)
    nh = np.clip(nx * h[0] + ny * h[1] + nz * h[2], 0, 1)
    spec = a2 / (np.pi * (nh * nh * (a2 - 1) + 1) ** 2) * 0.25
    albedo = (c[..., :3] / 255.0) ** 2.2
    metal = s[..., 1] >= 230
    f0 = np.where(metal[..., None], albedo, (s[..., 1] / 255.0)[..., None])
    glow = np.where(s[..., 3] < 255, s[..., 3] / 254.0, 0)
    ao = n[..., 2] / 255.0
    out = albedo * np.where(metal, 0.15, 1)[..., None] * (diffuse * 2.2 + 0.55 * ao)[..., None] + f0 * (spec * diffuse * 2.2 + 0.35 * ao)[..., None] + albedo * glow[..., None] * 2
    return np.clip(out / (out * 0.25 + 0.95), 0, 1) ** (1 / 2.2) * 255


def sheet(names, path, zoom=7, columns=8, maps=True):
    pad = 4
    views = 4 if maps else 1
    tile = core.T * zoom
    w, h = columns * (tile * views + pad * 2) + pad, -(-len(names) // columns) * (tile + pad * 2 + 10) + pad
    img = Image.new("RGB", (w, h), (52, 52, 58))
    from PIL import ImageDraw
    draw = ImageDraw.Draw(img)
    for i, name in enumerate(names):
        c, n, s = build(name)
        checker = np.where((np.add.outer(np.arange(16), np.arange(16)) % 2)[..., None], 105, 85)
        a = c[..., 3:] / 255.0
        cut = c[..., 3].min() < 40
        show = c[..., :3] * a + checker * (1 - a) if cut else c[..., :3]
        l = lit(c, n, s)
        l = l * a + checker * (1 - a) if cut else l
        x, y = pad + (i % columns) * (tile * views + pad * 2), pad + (i // columns) * (tile + pad * 2 + 10)
        for k, v in enumerate((show, n[..., :3], s[..., :3], l)[:views] if maps else (show,)):
            img.paste(Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)).resize((tile, tile), Image.NEAREST), (x + k * tile, y))
        draw.text((x, y + tile), name[:tile * views // 6], fill=(230, 230, 230))
    img.save(path)


def main(args):
    if args and args[0] in ("--sheet", "--colors"):
        names = [n for a in args[2:] for n in core.TEXTURES if n == a or (a.endswith("*") and n.startswith(a[:-1])) or (a.startswith("*") and n.endswith(a[1:]))]
        sheet(names, args[1], maps=args[0] == "--sheet", columns=4 if args[0] == "--sheet" else 14, zoom=5 if args[0] == "--sheet" else 6)
        return
    names = args or list(core.TEXTURES)
    for name in names:
        folder = OUT / ("items" if name in items.NAMES else "creatures" if name in creatures.NAMES else "blocks")
        folder.mkdir(parents=True, exist_ok=True)
        for suffix, data in zip(("", "_n", "_s"), build(name)):
            Image.fromarray(data).save(folder / f"{name}{suffix}.png", optimize=True)
    print(f"{len(names)} textures, {3 * len(names)} files")


if __name__ == "__main__":
    main(sys.argv[1:])
