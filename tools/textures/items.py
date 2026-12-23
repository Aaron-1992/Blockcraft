"""Things to carry, and the small signs of the user interface."""
import numpy as np

from core import *
from building import COLOURS
from rock import CRYSTALS

NAMES = set()


def item(*names):
    def reg(fn):
        for n in names:
            NAMES.add(n)
            TEXTURES[n] = lambda name, fn=fn: (lambda p: (fn(p, name), p.material(shade=0.45, crisp=0.45))[1])(Paint(seed_of(name)))
        return fn
    return reg


# material: dark, middle, light, gloss, metal, reflectance
STUFF = {"wooden": ("5f4323", "95703c", "c49c60", 0.25, 0, 0.04), "stone": ("4d4d4f", "828284", "b1b0ad", 0.28, 0, 0.04), "copper": ("7d3f22", "cc7549", "f7b387", 0.70, 1, 0.04),
         "iron": ("74777d", "bfc3c8", "f0f2f3", 0.72, 1, 0.04), "golden": ("9f6c12", "ecb934", "fff0a0", 0.82, 1, 0.04), "diamond": ("1f7f86", "56d0d0", "d5fffb", 0.95, 0, 0.17),
         "leather": ("4f3019", "87552f", "b9824e", 0.25, 0, 0.04)}


def handle(p, a, b, w=0.72):
    p.line([a, b], w, w, "4d3218", bulge=0.6)
    n = np.array(b, float) - a
    n = np.array([-n[1], n[0]]) / np.hypot(*n) * 0.28
    s = -1 if n[1] > 0 else 1
    p.line([np.array(a) + n * s, np.array(b) + n * s], 0.34, 0.34, "a57a45", "8a6236", bulge=0.3, height=0.5)


def edge(p, pts, m, w=0.95, height=0.6):
    """a forged part: dark outline, body, bright edge"""
    d, c, l, gloss, metal, f0 = STUFF[m]
    kw = dict(gloss=gloss, metal=metal, f0=f0)
    p.line(pts, w + 0.45, w + 0.25, d, height=height, **kw)
    p.line(pts, w, w * 0.8, c, height=height + 0.2, **kw)
    q = np.array(pts, float) + np.array([-0.32, -0.36])
    p.line(q, w * 0.42, w * 0.3, l, height=height + 0.5, **{**kw, "gloss": min(1, gloss + 0.1)})


for _m in ("wooden", "stone", "copper", "iron", "golden", "diamond"):
    @item(f"{_m}_pickaxe")
    def _(p, name, m=_m):
        handle(p, (2.0, 14.2), (11.4, 4.8))
        edge(p, [(4.6, 2.6), (8.6, 2.4), (12.2, 4.0), (13.7, 7.6), (13.4, 11.6)], m)

    @item(f"{_m}_axe")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        handle(p, (2.4, 14.4), (12.6, 4.2))
        p.poly([(10.4, 7.4), (11.4, 6.0), (13.0, 7.0), (11.6, 8.6)], d, height=0.7, **kw)                     # behind the handle
        p.poly([(4.4, 6.0), (5.9, 2.4), (9.8, 0.6), (12.0, 5.6), (9.6, 8.0)], d, height=0.8, **kw)            # a wedge with a wide edge
        p.poly([(5.1, 5.6), (6.5, 2.9), (9.4, 1.5), (11.2, 5.5), (9.5, 7.2)], c, light=0.3, height=1.0, bulge=0.3, **kw)
        p.line([(4.9, 5.7), (6.2, 2.7), (9.5, 1.2)], 0.5, 0.5, l, height=1.5, **{**kw, "gloss": min(1, gloss + 0.1)})

    @item(f"{_m}_shovel")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        handle(p, (2.0, 14.2), (9.8, 6.4))
        p.oval(11.4, 4.8, 3.3, 2.5, d, angle=-np.pi / 4, height=0.7, gloss=gloss, metal=metal, f0=f0)
        p.oval(11.4, 4.8, 2.7, 1.9, c, angle=-np.pi / 4, light=0.35, height=0.9, gloss=gloss, metal=metal, f0=f0)
        p.line([(9.6, 5.0), (12.2, 2.6)], 0.36, 0.3, l, height=1.8, gloss=gloss, metal=metal, f0=f0)

    @item(f"{_m}_hoe")
    def _(p, name, m=_m):
        handle(p, (2.4, 14.4), (11.6, 4.2))
        edge(p, [(5.6, 3.6), (8.2, 2.2), (12.2, 3.8)], m, 0.85)

    @item(f"{_m}_sword")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        p.line([(1.9, 14.1), (4.6, 11.4)], 0.8, 0.7, "4d3218", bulge=0.7)
        p.oval(1.8, 14.2, 0.95, 0.95, c, height=0.6, **kw)
        p.poly([(4.4, 9.6), (6.0, 11.6), (14.6, 3.4), (14.9, 1.1), (12.6, 1.4)], d, height=0.4, **kw)
        p.poly([(4.9, 10.0), (6.0, 11.0), (14.1, 3.2), (14.3, 1.7), (12.8, 1.9)], c, height=0.7, **kw)
        p.line([(5.0, 10.2), (13.6, 1.9)], 0.42, 0.34, l, height=1.0, **{**kw, "gloss": min(1, gloss + 0.12)})
        p.line([(3.2, 8.6), (7.4, 12.8)], 0.72, 0.72, d, height=1.0, **kw)
        p.line([(3.2, 8.4), (7.2, 12.4)], 0.32, 0.32, l, height=1.3, **kw)

for _m in ("leather", "copper", "iron", "golden", "diamond"):
    @item(f"{_m}_helmet")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        p.poly([(2.4, 6.6), (4.4, 3.4), (11.6, 3.4), (13.6, 6.6), (13.6, 12.6), (2.4, 12.6)], d, height=0.4, **kw)
        p.poly([(3.0, 6.8), (4.8, 4.0), (11.2, 4.0), (13.0, 6.8), (13.0, 12.0), (3.0, 12.0)], c, light=0.35, height=0.8, bulge=0.4, **kw)
        p.line([(4.4, 5.6), (6.6, 4.4), (10, 4.4)], 0.42, 0.35, l, height=1.6, **kw)
        p.erase(((p.x > 5.4) & (p.x < 10.6) & (p.y > 8.8)).astype(float))

    @item(f"{_m}_chestplate")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        p.poly([(1.4, 2.6), (14.6, 2.6), (14.6, 7.4), (1.4, 7.4)], d, height=0.4, **kw)
        p.poly([(3.6, 2.6), (12.4, 2.6), (12.0, 14.2), (4.0, 14.2)], d, height=0.5, **kw)
        p.poly([(1.9, 3.1), (14.1, 3.1), (14.1, 6.8), (1.9, 6.8)], c, light=0.3, height=0.8, **kw)
        p.poly([(4.3, 3.1), (11.7, 3.1), (11.4, 13.6), (4.6, 13.6)], c, light=0.35, height=1.0, bulge=0.3, **kw)
        p.erase(((np.abs(p.x - 8) < 2.6 - (p.y - 1.5) * 0.45) & (p.y < 5.4)).astype(float))
        p.line([(8, 6.4), (8, 13.2)], 0.24, 0.24, d, height=1.2, **kw)
        p.line([(4.9, 6.6), (5.1, 11)], 0.4, 0.3, l, height=1.6, **kw), p.line([(2.4, 3.8), (4.6, 3.6)], 0.36, 0.3, l, height=1.6, **kw)

    @item(f"{_m}_leggings")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        for x0, x1 in ((3.0, 7.7), (8.3, 13.0)):
            p.poly([(x0, 2.2), (x1, 2.2), (x1, 14.8), (x0, 14.8)], d, height=0.4, **kw)
            p.poly([(x0 + 0.6, 4.2), (x1 - 0.6, 4.2), (x1 - 0.6, 14.2), (x0 + 0.6, 14.2)], c, light=0.3, height=0.8, bulge=0.3, **kw)
            p.line([(x0 + 1.3, 5.4), (x0 + 1.3, 12)], 0.4, 0.3, l, height=1.5, **kw)
        p.poly([(2.8, 2.0), (13.2, 2.0), (13.2, 4.6), (2.8, 4.6)], c, light=0.3, height=1.2, **kw)
        p.line([(3.2, 4.5), (12.8, 4.5)], 0.24, 0.24, d, height=1.5, **kw)

    @item(f"{_m}_boots")
    def _(p, name, m=_m):
        d, c, l, gloss, metal, f0 = STUFF[m]
        kw = dict(gloss=gloss, metal=metal, f0=f0)
        for s in (-1, 1):
            x = 8 + s * 3.6
            p.poly([(x - 1.9, 4.0), (x + 1.9, 4.0), (x + 1.9, 13.0), (x - 1.9, 13.0)], d, height=0.4, **kw)
            p.poly([(x - 2.4 + s * 0.5, 10.0), (x + 2.4 + s * 0.5, 10.0), (x + 2.4 + s * 0.5, 13.4), (x - 2.4 + s * 0.5, 13.4)], d, height=0.5, **kw)
            p.poly([(x - 1.3, 4.6), (x + 1.3, 4.6), (x + 1.3, 12.6), (x - 1.3, 12.6)], c, light=0.3, height=0.9, bulge=0.3, **kw)
            p.poly([(x - 1.8 + s * 0.5, 10.5), (x + 1.8 + s * 0.5, 10.5), (x + 1.8 + s * 0.5, 12.8), (x - 1.8 + s * 0.5, 12.8)], c, light=0.3, height=1.0, **kw)
            p.line([(x - 0.8, 5.4), (x - 0.8, 9.4)], 0.36, 0.3, l, height=1.6, **kw)


# --- raw materials ----------------------------------------------------------------------------------------------------
@item("stick")
def _(p, name):
    handle(p, (3.2, 13.6), (12.8, 3.2), 0.85)


def lump(p, cols, gloss=0.3, metal=0.0, f0=0.04, seed=1, facets=9, glow=0.0):
    r = np.random.default_rng(seed)
    p.oval(8, 9, 5.7, 4.7, cols[0], light=0.1, gloss=gloss, metal=metal, f0=f0)
    for i in range(facets):
        a, d = r.random() * 6.28, r.random() * 3.0
        x, y = 7.8 + np.cos(a) * d, 8.6 + np.sin(a) * d * 0.8
        q = np.sort(r.random(5)) * 6.28
        t = r.random() * 0.5 + 0.5 * np.clip(0.5 - (x + y - 16.4) / 8, 0, 1)
        p.poly([(x + np.cos(k) * 2.6, y + np.sin(k) * 2.2) for k in q], ramp(np.array([[t]]), *cols)[0, 0], height=0.5 + t, gloss=gloss, metal=metal, f0=f0, glow=glow)


for _n, _c, _g, _k in (("coal", ("0d0e11", "202328", "3d424b", "5d6470"), 0.55, 1), ("charcoal", ("17120f", "2d2520", "4a3f37", "665a50"), 0.12, 5), ("flint", ("24262a", "3f4349", "5f656c", "868d94"), 0.7, 9),
                       ("clay_ball", ("7e8694", "98a1ae", "b2bac5", "ccd2da"), 0.4, 3)):
    item(_n)(lambda p, name, c=_c, g=_g, k=_k: lump(p, c, g, seed=k))
for _n, _c in (("copper", ("6d3018", "a8562f", "dc8854", "f6b98c")), ("iron", ("7a5c4a", "b48d74", "dcb79e", "f4dccb")), ("gold", ("946012", "d49b28", "f7ce4e", "fff0a0"))):
    item("raw_" + _n)(lambda p, name, c=_c: lump(p, c, 0.55, 1.0, seed=11, facets=12))


def ingot(p, d, c, l, gloss=0.75, metal=1.0, f0=0.04):
    kw = dict(gloss=gloss, metal=metal, f0=f0)
    p.poly([(1.4, 9.0), (4.2, 5.4), (14.6, 5.0), (14.8, 8.4), (12.2, 12.4), (1.6, 12.6)], d, **kw)
    p.poly([(4.4, 6.0), (13.8, 5.6), (11.6, 8.8), (2.4, 9.1)], l, light=0.15, height=0.8, bulge=0.2, **kw)
    p.poly([(2.2, 9.5), (11.6, 9.2), (11.6, 11.9), (2.2, 12.1)], c, light=0.2, height=0.5, bulge=0.2, **kw)
    p.poly([(12.1, 9.0), (14.2, 6.0), (14.2, 8.2), (12.1, 11.6)], d, height=0.4, **kw)


item("copper_ingot")(lambda p, n: ingot(p, "6f351c", "b8653c", "ee9e72"))
item("iron_ingot")(lambda p, n: ingot(p, "75787e", "adb1b7", "e6e9eb"))
item("gold_ingot")(lambda p, n: ingot(p, "95640f", "dca72b", "ffe06c", 0.85))
item("brick")(lambda p, n: ingot(p, "5e2a1d", "964834", "bd6b52", 0.12, 0.0))


def gem(p, cols, cut="round", f0=0.08):
    d, m, l, w = (rgb(c) for c in cols)
    kw = dict(gloss=0.95, f0=f0, skin=0.5)
    if cut == "tall":
        outline = [(5.6, 1.8), (10.4, 1.8), (13.0, 5.0), (13.0, 11.0), (10.4, 14.2), (5.6, 14.2), (3.0, 11.0), (3.0, 5.0)]
        inner = [(6.4, 4.4), (9.6, 4.4), (10.8, 6.0), (10.8, 10.0), (9.6, 11.6), (6.4, 11.6), (5.2, 10.0), (5.2, 6.0)]
    elif cut == "brilliant":
        outline = [(4.4, 2.8), (11.6, 2.8), (14.8, 6.4), (8.0, 14.6), (8.0, 14.6), (1.2, 6.4), (1.2, 6.4), (1.2, 6.4)]
        inner = [(5.4, 3.8), (10.6, 3.8), (11.2, 6.2), (8.0, 12.0), (8.0, 12.0), (4.8, 6.2), (4.8, 6.2), (4.8, 6.2)]
    else:
        q = np.arange(8) * np.pi / 4 - np.pi * 5 / 8
        outline = [(8 + 6.0 * np.cos(a), 8.2 + 5.6 * np.sin(a)) for a in q]
        inner = [(8 + 3.2 * np.cos(a), 8.0 + 2.9 * np.sin(a)) for a in q]
    p.poly(outline, d * 0.7, height=0.2, **kw)
    n = len(outline)
    for i in range(n):
        a, b = np.array(outline[i]), np.array(outline[(i + 1) % n])
        if np.hypot(*(a - b)) < 0.1:
            continue
        mid = (a + b) / 2 - 8
        t = 0.5 - (mid[0] + mid[1]) / 14
        c = m * (1 - t) + l * t if t > 0.5 else d * (1 - t * 2) + m * t * 2
        p.poly([a * 0.93 + 0.07 * 8, b * 0.93 + 0.07 * 8, inner[(i + 1) % n], inner[i]], c, height=0.4 + 0.5 * t, soft=1.0, **kw)
    p.poly(inner, m * 0.4 + l * 0.6, light=0.5, height=1.1, **kw)
    p.line([(inner[0][0] + 0.5, inner[0][1] + 0.7), (inner[1][0] - 0.8, inner[1][1] + 0.7)], 0.35, 0.3, w, height=1.3, **kw)


item("ruby")(lambda p, n: gem(p, ("5e0716", "c0162f", "f5566b", "ffd4da")))
item("emerald")(lambda p, n: gem(p, ("05522c", "17a35a", "6fe8a4", "dcffea"), "tall"))
item("diamond")(lambda p, n: gem(p, ("1f7f86", "56d0d0", "b0fbf5", "ffffff"), "brilliant", 0.17))
item("lapis_lazuli")(lambda p, n: lump(p, ("0f2168", "2243ae", "4f74d8", "8fb0f4"), 0.45, seed=21, facets=11))


for _c in CRYSTALS:
    @item(_c + "_shard")
    def _(p, name, c=_c):
        d, m, l, w = CRYSTALS[c]
        kw = dict(gloss=0.95, skin=0.7, f0=0.06, glow=0.2)
        p.poly([(3.2, 13.8), (5.0, 6.4), (11.4, 1.6), (13.2, 3.4), (9.6, 10.6)], d, height=0.3, **kw)
        p.poly([(3.6, 13.2), (5.4, 6.8), (11.4, 2.2), (8.0, 8.2)], l, light=0.25, height=0.8, **kw)
        p.poly([(3.8, 13.3), (8.2, 8.4), (11.8, 2.4), (12.7, 3.5), (9.3, 10.2)], m, light=0.25, height=0.6, **kw)
        p.line([(5.6, 9.2), (6.4, 6.8), (9.4, 4.4)], 0.3, 0.25, w, height=1.2, **kw)


@item("snowball")
def _(p, name):
    p.oval(8, 8.4, 5.4, 5.2, "dfe9f3", light=0.22, bulge=0.9, gloss=0.3, skin=0.5)
    r = np.random.default_rng(3)
    for i in range(14):
        a, d = r.random() * 6.28, r.random() ** 0.5 * 4.4
        p.oval(8 + np.cos(a) * d, 8.4 + np.sin(a) * d, 0.9, 0.7, "ffffff" if i % 3 else "c3d4e6", height=2.6, light=0.1, skin=0.5)


@item("string")
def _(p, name):
    t = np.linspace(0, 1, 60)
    p.line(np.stack([8 + (2 + 3.6 * t) * np.cos(t * 15), 8 + (2 + 3.6 * t) * np.sin(t * 15) * 0.8], 1), 0.36, 0.36, "b9b5aa", "f4f2ec", bulge=0.4)
    p.curve((13, 9.5), (14.4, 12), (12.6, 14.4), 0.34, 0.25, "e8e5dc")


@item("leather")
def _(p, name):
    p.poly([(2.6, 3.0), (6.6, 4.0), (9.8, 3.8), (13.4, 2.6), (12.4, 7.6), (13.8, 13.2), (8.2, 12.4), (2.4, 13.6), (3.8, 8.2)], "6d4322", height=0.2)
    p.poly([(3.6, 4.0), (6.8, 4.8), (9.8, 4.6), (12.4, 3.6), (11.6, 7.6), (12.6, 12.2), (8.2, 11.6), (3.6, 12.6), (4.6, 8.2)], "a26a3a", light=0.25, height=0.5, bulge=0.4)
    p.speckle(0.10)


@item("feather")
def _(p, name):
    p.leaf(3.4, 13.2, -0.83, 14.2, 2.2, "c9ccd0", "ffffff", height=0.3, skin=0.5)
    p.curve((2.0, 14.6), (7.4, 9.0), (12.2, 3.0), 0.3, 0.16, "8d8a80", "c9c6bc", height=1.0)
    for t in (0.35, 0.55, 0.72):
        x, y = 3.4 + 9.6 * t, 13.2 - 10.4 * t
        p.line([(x, y), (x + 1.6, y + 0.6)], 0.16, 0.12, "9ea2a8", height=0.8)


@item("bone")
def _(p, name):
    p.line([(4.4, 11.6), (11.6, 4.4)], 1.0, 1.0, "d6cfb8", bulge=0.7)
    for x, y in ((3.0, 11.4), (4.6, 13.0), (11.4, 3.0), (13.0, 4.6)):
        p.oval(x, y, 1.45, 1.45, "e6e0cc", light=0.3, bulge=0.8)
    p.line([(4.8, 10.6), (10.6, 4.8)], 0.32, 0.32, "f8f5ea", height=1.0)


def heap(p, tones, seed):
    r = np.random.default_rng(seed)
    for i in range(150):
        t = r.random()
        w = 6.2 * (0.25 + 0.75 * t)
        x, y = 8 + (r.random() * 2 - 1) * w, 4.6 + 8.6 * t
        v = np.clip(0.75 - 0.5 * (x - 2) / 12 + 0.35 * (r.random() - 0.5), 0, 1)
        p.oval(x, y, 0.75, 0.6, ramp(np.array([[v]]), *tones)[0, 0], height=1.0 * t, light=0.1)


item("bone_meal")(lambda p, n: heap(p, ("b8b2a0", "ddd8c8", "f7f4ea"), 4))
item("gunpowder")(lambda p, n: heap(p, ("2a2a2c", "4d4d50", "77777a"), 5))


@item("paper")
def _(p, name):
    p.poly([(3.0, 2.6), (11.4, 1.6), (13.4, 13.2), (4.6, 14.4)], "a9a18a", height=0.1)
    p.poly([(3.6, 3.1), (11.0, 2.2), (12.8, 12.8), (5.0, 13.8)], "efe9d6", light=0.12, height=0.3)
    for i in range(4):
        p.line([(5.0 + i * 0.25, 5.4 + i * 2.0), (10.4 + i * 0.25, 4.8 + i * 2.0)], 0.22, 0.22, "9b937c", height=0.2)


@item("book")
def _(p, name):
    p.poly([(2.2, 4.0), (10.6, 2.0), (13.6, 11.2), (5.2, 14.4)], "5a1d18", height=0.2, gloss=0.3)
    p.poly([(5.4, 12.4), (13.2, 9.8), (13.6, 11.4), (5.4, 14.2)], "e8e0c8", height=0.2)
    p.poly([(2.8, 4.4), (10.2, 2.6), (12.8, 10.0), (5.2, 12.6)], "a23a2e", light=0.25, height=0.8, gloss=0.35, bulge=0.2)
    p.line([(5.0, 6.4), (9.4, 5.2)], 0.36, 0.36, "e6bf5a", height=1.2, gloss=0.6), p.line([(5.6, 8.0), (9.0, 7.0)], 0.28, 0.28, "e6bf5a", height=1.2, gloss=0.6)


@item("wheat_seeds")
def _(p, name):
    for x, y, a in ((5, 5, 0.4), (9.4, 4.2, 1.2), (12, 7.8, 0.1), (4.2, 9.4, 2.2), (8.2, 9.0, 0.9), (11.0, 12.0, 2.7), (6.4, 12.8, 0.2)):
        p.oval(x, y, 1.6, 0.95, "7f8a3c", angle=a, light=0.35, bulge=0.8), p.oval(x - 0.2, y - 0.25, 0.7, 0.3, "c3cc7c", angle=a, height=1.0)


# "wheat" is also a crop block, its item has a name of its own
@item("wheat_sheaf")
def _(p, name):
    r = np.random.default_rng(5)
    for i in range(12):
        dx = (i - 5.5) * 0.95
        x, y = 9.0 + dx * 0.8, 2.6 + abs(dx) * 0.35 + r.random()
        p.curve((5.6 - dx * 0.35, 14.6), (7.6, 9.6), (x, y + 2), 0.32, 0.26, "a87f2c", "d9b24c", height=0.05 * i)
        for q in range(4):
            p.oval(x + (0.35 if q % 2 else -0.35), y + q * 0.8, 0.5, 0.55, "f0d67c" if q % 2 else "cf9f3a", height=0.8)
    p.line([(5.4, 10.2), (9.0, 11.2)], 0.5, 0.5, "7a5220", height=1.2)


# --- food -------------------------------------------------------------------------------------------------------------
@item("apple", "golden_apple")
def _(p, name):
    gold = name.startswith("g")
    kw = dict(gloss=0.8 if gold else 0.6, metal=0.0, f0=0.7 if gold else 0.04)
    d, c, l = ("a06c12", "efbc34", "fff3b0") if gold else ("7c0f14", "cc2324", "ff8f78")
    p.oval(6.0, 9.2, 3.9, 4.6, d, light=0.2, **kw), p.oval(10.0, 9.2, 3.9, 4.6, d, light=0.2, **kw)
    p.oval(6.1, 9.0, 3.3, 4.0, c, light=0.35, height=0.5, **kw), p.oval(9.8, 9.0, 3.3, 4.0, c, light=0.35, height=0.5, **kw)
    p.oval(5.2, 7.2, 0.9, 1.2, l, height=2.6, light=0, **kw)
    p.curve((8, 5.6), (8, 3.4), (9.6, 1.8), 0.42, 0.36, "4c331a", "7a5830", height=1.0)
    p.leaf(8.4, 3.6, -0.35, 4.4, 1.0, "3f7a26", "9ccc58", vein=0.2, height=1.0, skin=0.4)


@item("bread")
def _(p, name):
    p.line([(4.4, 11.2), (11.6, 5.4)], 3.3, 3.3, "7a4717", bulge=0.5)
    p.line([(4.4, 10.9), (11.6, 5.1)], 2.8, 2.8, "bd7c33", bulge=0.8, height=0.3)
    for t in (0.12, 0.42, 0.72):
        x, y = 4.6 + 7 * t, 10.6 - 5.8 * t
        p.line([(x - 0.4, y - 1.8), (x + 1.5, y + 0.9)], 0.45, 0.35, "efcf8c", height=1.8)
    p.speckle(0.06)


def berries(p, c, l, n=3, glow=0.0):
    p.curve((8.6, 6), (9.4, 3.4), (7.2, 1.6), 0.36, 0.3, "4c6a2a", "7d9a48")
    p.leaf(8.8, 4.2, -0.1, 4.8, 1.2, "3f7a30", "95c45c", vein=0.2, skin=0.4)
    for x, y in ((5.2, 9.0), (10.6, 9.4), (7.8, 12.0))[:n]:
        p.oval(x, y, 2.6, 2.6, c, light=0.42, bulge=0.9, gloss=0.75, skin=0.4, glow=glow), p.oval(x - 0.8, y - 0.9, 0.65, 0.6, l, height=2.8, light=0, gloss=0.8, glow=glow)


item("berries")(lambda p, n: berries(p, "bd1c36", "ff9aa4"))
item("glow_berries")(lambda p, n: berries(p, "ffab35", "fff4c4", glow=0.8))


@item("melon_slice")
def _(p, name):
    x, y = p.x - 3.0, p.y - 3.2
    d = np.hypot(x, y)
    wedge = (p.x - 3.0 > -0.6) & (p.y - 3.2 > -0.6)
    p.put(smooth(12.2, 11.8, d) * wedge, ramp(0.5 + 0.4 * noise(5, seed=6), "2c5a1e", "5a8f34"), 0.3, gloss=0.5)
    p.put(smooth(10.9, 10.5, d) * wedge, np.broadcast_to(rgb("dfe8b4"), (S, S, 3)), 0.2)
    p.put(smooth(10.1, 9.6, d) * wedge, ramp(0.6 + 0.3 * noise(6, seed=7) - 0.02 * d, "b81e2c", "e23c44", "f46a68"), 0.4, gloss=0.6, skin=0.5)
    for sx, sy in ((5.4, 5.2), (8.6, 5.6), (5.8, 8.6), (9.0, 8.8), (6.4, 11.2), (11.2, 6.2)):
        p.oval(sx, sy, 0.45, 0.62, "1d1512", angle=0.6, height=0.9, gloss=0.6)


@item("carrot")
def _(p, name):
    for dx in (-1.6, 0, 1.6):
        p.curve((11.2, 4.8), (12.4 + dx * 0.4, 3), (13.2 + dx, 1.4 + abs(dx) * 0.4), 0.5, 0.3, "3f7a28", "86b84a", skin=0.4)
    p.line([(10.8, 5.2), (2.4, 13.8)], 2.4, 0.35, "a8480e", bulge=0.4)
    p.line([(10.6, 5.2), (2.8, 13.2)], 1.95, 0.2, "ee7d1e", bulge=0.8, height=0.3)
    for t in (0.2, 0.42, 0.62):
        x, y = 10.6 - 7.8 * t, 5.2 + 8 * t
        p.line([(x - 0.9, y - 0.5), (x + 0.2, y + 0.6)], 0.18, 0.18, "b8560f", height=1.6)
    p.line([(9.4, 4.8), (5.6, 8.8)], 0.36, 0.2, "ffb868", height=2.0)


def tuber(p, d, c, l, steam=False):
    p.oval(8, 8.6, 6.0, 4.5, d, angle=-0.5, light=0.1), p.oval(7.8, 8.4, 5.4, 3.9, c, angle=-0.5, light=0.32, height=0.4, bulge=0.7)
    for x, y in ((5.4, 9.6), (9.4, 6.6), (9.8, 10.2), (7.0, 7.0)):
        p.oval(x, y, 0.55, 0.36, d, height=2.0, light=0)
    p.oval(6.0, 7.4, 1.2, 0.5, l, angle=-0.6, height=2.8, light=0)


item("potato")(lambda p, n: tuber(p, "7f5a2c", "c99b58", "f0d29a"))


@item("baked_potato")
def _(p, name):
    tuber(p, "5a3616", "9c642c", "d09a58")
    p.poly([(4.6, 8.2), (10.6, 5.4), (11.6, 7.2), (5.8, 10.2)], "f3dd8c", height=2.4, light=0.15), p.oval(8.2, 7.6, 1.4, 1.0, "fff2ae", angle=-0.4, height=2.8)


def meat(p, d, c, l, bone=True, kind=0):
    if bone:
        p.line([(3.6, 13.0), (6.0, 10.4)], 0.9, 0.9, "e6dfca", bulge=0.7), p.oval(2.8, 12.6, 1.0, 1.0, "f3eedd"), p.oval(4.0, 13.8, 1.0, 1.0, "f3eedd")
    if kind == 0:      # a steak
        p.oval(8.6, 7.6, 5.6, 4.3, d, angle=-0.55, light=0.1), p.oval(8.5, 7.3, 5.0, 3.7, c, angle=-0.55, light=0.3, height=0.4)
        p.curve((4.6, 8.6), (8.0, 9.4), (12.4, 5.0), 0.34, 0.3, l, height=1.8), p.curve((6.4, 5.4), (9.4, 6.6), (12.0, 7.6), 0.24, 0.2, l, height=1.8)
    elif kind == 1:    # a leg
        p.oval(9.4, 6.4, 4.8, 3.9, d, angle=-0.75, light=0.1), p.oval(9.3, 6.2, 4.2, 3.3, c, angle=-0.75, light=0.35, height=0.4, bulge=0.8), p.oval(8.0, 4.8, 1.3, 0.8, l, angle=-0.7, height=2.8, light=0)
    else:              # chops
        p.oval(9.6, 7.0, 4.4, 4.0, d, light=0.1), p.oval(9.5, 6.8, 3.7, 3.3, c, light=0.3, height=0.4), p.line([(5.8, 10.4), (9.0, 7.4), (11.6, 8.4)], 0.42, 0.3, "f0e8d4", height=1.6), p.oval(9.0, 4.9, 1.6, 0.6, l, angle=-0.3, height=2.2, light=0)
    p.gloss[:] = np.where(p.gloss == 0.2, 0.5, p.gloss)
    p.speckle(0.05)


RAW, DONE = ("7e1a1c", "c23b3c", "f0b0a4"), ("41210f", "7d4522", "b87a48")
for _n, _raw, _done, _k, _b in (("beef", "raw_beef", "steak", 0, False), ("pork", "raw_pork", "cooked_pork", 2, True), ("mutton", "raw_mutton", "cooked_mutton", 1, True), ("chicken", "raw_chicken", "cooked_chicken", 1, True),
                                ("venison", "raw_venison", "cooked_venison", 0, True), ("hare", "raw_hare", "cooked_hare", 2, True)):
    _cols = {"chicken": ("b88468", "e8bfa4", "fbe6d6"), "pork": ("a4454e", "e08890", "fbd0cc"), "venison": ("5c0f16", "962430", "d88a80")}.get(_n, RAW)
    _hot = {"chicken": ("7a4312", "c07a2c", "ecb868"), "pork": ("6e3a18", "b06f3c", "e2b07c")}.get(_n, DONE)
    item(_raw)(lambda p, n, c=_cols, k=_k, b=_b: meat(p, *c, b, k))
    item(_done)(lambda p, n, c=_hot, k=_k, b=_b: meat(p, *c, b, k))


@item("raw_trout", "cooked_trout")
def _(p, name):
    raw = name.startswith("raw")
    d, c, l = ("3f5a4c", "7f9f86", "e6ead8") if raw else ("5a3616", "a86f34", "e6bc7c")
    p.poly([(2.2, 10.2), (5.4, 10.4), (4.6, 13.6), (2.6, 14.0)], d, height=0.3), p.poly([(1.8, 10.0), (5.0, 9.6), (5.4, 11.4), (2.0, 11.6)], d, height=0.3)
    p.oval(9.0, 7.4, 5.9, 2.9, d, angle=-0.72, gloss=0.75, skin=0.2), p.oval(9.1, 7.6, 5.2, 2.3, c, angle=-0.72, height=0.4, gloss=0.75), p.oval(9.8, 8.6, 4.2, 1.0, l, angle=-0.72, height=1.2, gloss=0.7)
    p.poly([(7.4, 4.0), (9.4, 3.6), (9.0, 5.8)], d, height=0.8), p.oval(12.4, 4.4, 0.55, 0.55, "f2ecd0", height=2.0), p.oval(12.5, 4.4, 0.3, 0.3, "15120f", height=2.2)
    if raw:
        for x, y in ((6.6, 8.6), (8.2, 7.0), (9.8, 6.0), (8.4, 9.0), (10.4, 7.4)):
            p.oval(x, y, 0.34, 0.34, "a83a34", height=2.0)


@item("bowl", "mushroom_stew")
def _(p, name):
    p.poly([(1.6, 7.0), (14.4, 7.0), (11.4, 13.4), (4.6, 13.4)], "6d4a24", light=0.35, bulge=0.5), p.oval(8, 7.0, 6.5, 2.0, "8f6636", height=1.0)
    p.oval(8, 7.0, 5.4, 1.5, "4a3018" if name == "bowl" else "a8703a", height=0.6, gloss=0.2 if name == "bowl" else 0.8)
    if name != "bowl":
        for x, y, c in ((5.6, 6.8, "e6d4b0"), (8.6, 6.4, "c8402e"), (10.6, 7.2, "e6d4b0"), (7.6, 7.6, "8a5a34")):
            p.oval(x, y, 1.1, 0.6, c, height=1.0)


# --- gear -------------------------------------------------------------------------------------------------------------
@item("shears")
def _(p, name):
    for a, b, c in (((3.0, 3.4), (8.4, 8.8), (12.6, 9.4)), ((4.6, 2.2), (8.6, 8.8), (9.4, 12.8))):
        p.line([a, b], 0.5, 1.05, "9ba0a7", "d9dde1", bulge=0.5, gloss=0.75, metal=1.0), p.curve(b, ((b[0] + c[0]) / 2, (b[1] + c[1]) / 2), c, 0.6, 0.6, "6d3a24")
    for x, y in ((12.4, 11.0), (10.8, 12.6)):
        t = np.linspace(0, 6.28, 16)
        p.line(np.stack([x + 1.5 * np.cos(t), y + 1.5 * np.sin(t)], 1), 0.5, 0.5, "8a4a2c", bulge=0.5)
    p.oval(8.5, 8.7, 0.7, 0.7, "e8ebee", height=1.4, gloss=0.7, metal=1.0)


@item("flint_and_steel")
def _(p, name):
    t = np.linspace(0.6, 5.4, 18)
    p.line(np.stack([6.0 + 3.6 * np.cos(t), 6.0 + 3.6 * np.sin(t)], 1), 0.95, 0.95, "7f848b", "cfd3d8", bulge=0.7, gloss=0.7, metal=1.0)
    p.poly([(8.2, 9.0), (12.4, 7.8), (14.2, 11.4), (11.0, 14.4), (8.4, 12.8)], "2a2c31", height=0.3, gloss=0.7), p.poly([(8.8, 9.4), (12.0, 8.4), (12.4, 11.2), (9.6, 12.2)], "5d636b", light=0.4, height=0.9, gloss=0.75)
    p.oval(9.4, 7.6, 0.6, 0.6, "ffcf5a", height=1.4, glow=1.0)


@item("bucket", "water_bucket", "lava_bucket")
def _(p, name):
    t = np.linspace(np.pi, 2 * np.pi, 14)
    p.line(np.stack([8 + 5.4 * np.cos(t), 6.0 + 4.2 * np.sin(t)], 1), 0.36, 0.36, "8d9299", gloss=0.6, metal=1.0)
    p.poly([(2.4, 6.0), (13.6, 6.0), (11.6, 14.6), (4.4, 14.6)], "6c7178", gloss=0.65, metal=1.0), p.poly([(3.2, 6.4), (12.8, 6.4), (11.0, 14.0), (5.0, 14.0)], "b4b9bf", light=0.45, height=0.6, bulge=0.4, gloss=0.7, metal=1.0)
    p.oval(8, 6.0, 5.7, 1.7, "d5d9dd", height=1.0, gloss=0.7, metal=1.0)
    c = {"bucket": "3d4046", "water_bucket": "2f6fd0", "lava_bucket": "ff7a1a"}[name]
    p.oval(8, 6.1, 4.8, 1.2, c, height=0.6, gloss=0.95 if "water" in name else 0.4, glow=0.95 if "lava" in name else 0.0)
    if name != "bucket":
        p.oval(6.6, 5.8, 1.4, 0.4, "a8d0ff" if "water" in name else "ffe28a", height=0.8, gloss=0.9, glow=1.0 if "lava" in name else 0.0)


@item("bow")
def _(p, name):
    p.line([(3.2, 13.8), (13.8, 3.2)], 0.2, 0.2, "e4e0d4")
    p.curve((3.0, 14.0), (3.0, 3.0), (14.0, 3.0), 0.55, 0.55, "4f3318", bulge=0.5, n=20), p.curve((3.2, 13.6), (3.6, 3.6), (13.6, 3.2), 0.28, 0.28, "a87c44", height=0.6, n=20)
    p.line([(4.8, 7.0), (7.0, 4.8)], 0.95, 0.95, "7a2f1e", height=0.7, bulge=0.5)


@item("arrow")
def _(p, name):
    p.line([(3.4, 12.6), (12.0, 4.0)], 0.42, 0.42, "8f6a3c", bulge=0.5)
    p.poly([(11.0, 3.0), (14.6, 1.4), (13.0, 5.0)], "aeb4bb", height=0.8, gloss=0.7, metal=1.0)
    for d in (0, 1.4):
        p.line([(3.6 + d, 12.4 - d), (1.8 + d, 12.0 - d)], 0.5, 0.35, "e8e8e6", height=0.5), p.line([(3.6 + d, 12.4 - d), (4.0 + d, 14.2 - d)], 0.5, 0.35, "c9cacc", height=0.5)


@item("compass")
def _(p, name):
    p.oval(8, 8, 6.4, 6.4, "8a6218", gloss=0.75, f0=0.7), p.oval(8, 8, 5.6, 5.6, "d9a93c", height=0.5, light=0.35, gloss=0.75, f0=0.7), p.oval(8, 8, 4.5, 4.5, "ece6d2", height=0.3, light=0.05, gloss=0.8)
    p.poly([(8.0, 3.9), (9.3, 8.0), (6.7, 8.0), (6.7, 8.0)], "c22a24", height=0.8), p.poly([(6.7, 8.0), (9.3, 8.0), (8.0, 12.1), (8.0, 12.1)], "3b4048", height=0.8), p.oval(8, 8, 0.7, 0.7, "f7e7b0", height=1.2, f0=0.7)


@item("spawn_egg")
def _(p, name):
    p.oval(8, 8.6, 4.6, 5.8, "b9a98a", light=0.3, bulge=0.9), [p.oval(x, y, s, s, "7c6a4c", height=3.0) for x, y, s in ((6, 7, 0.9), (9.6, 5.6, 0.8), (9.8, 10.4, 1.0), (6.6, 11.4, 0.8), (7.8, 8.8, 0.6))]


# --- signs of the interface -------------------------------------------------------------------------------------------
def sign(p, shape, fill, name, dark="1b1416"):
    x = p.x
    p.put(shape(0.9), np.broadcast_to(rgb(dark), (S, S, 3)), 0)
    if not name.endswith("empty"):
        body = shape(0.0) * ((x < 8) if name.endswith("half") else 1)
        p.put(body, fill, 0.5)


@item("heart_full", "heart_half", "heart_empty")
def _(p, name):
    def shape(grow):
        x, y = (np.abs(p.x - 8)) / (6.1 + grow), (p.y - 6.9) / (6.1 + grow)
        d = np.where(y < 0, np.hypot((x - 0.5) / 0.5, y / 0.56), x / np.maximum(1.0 - np.maximum(y, 0) / 1.12, 0.001))
        return smooth(1.06, 0.94, d) * (y < 1.12)
    c = ramp(0.75 - 0.045 * (p.x - 4) - 0.05 * (p.y - 4), "7c0d18", "d2202e", "ff6a63")
    sign(p, shape, mix(c, rgb("ffd8d2"), smooth(1.4, 0.8, np.hypot(p.x - 5.2, p.y - 5.4))), name)


@item("food_full", "food_half", "food_empty")
def _(p, name):
    def shape(grow):
        leg = smooth(0.25, -0.25, np.hypot((p.x - 9.8) * 0.95, (p.y - 6.2)) - 4.0 - grow)
        t = np.clip(((p.x - 3.4) - (p.y - 12.6)) / 8.0, 0, 1)
        bone = smooth(0.25, -0.25, np.hypot(p.x - 3.4 - 4 * t, p.y - 12.6 + 4 * t) - 0.95 - grow)
        return np.maximum(leg, bone)
    c = ramp(0.8 - 0.05 * (p.x - 5) - 0.05 * (p.y - 3), "5e3214", "b06a2c", "eeb068")
    sign(p, shape, mix(c, rgb("f1ead6"), smooth(6.9, 6.3, p.x) * smooth(8.8, 9.6, p.y)), name)


@item("armor_full", "armor_half", "armor_empty")
def _(p, name):
    def shape(grow):
        x, y = np.abs(p.x - 8), p.y
        w = 5.4 - np.maximum(y - 8.4, 0) ** 1.6 * 0.42
        return smooth(0.25, -0.25, x - w - grow) * smooth(1.8 - grow, 2.4 - grow, y) * smooth(14.6 + grow, 14.0 + grow, y)
    sign(p, shape, ramp(0.8 - 0.06 * (p.x - 4) - 0.02 * (p.y - 4), "5f656d", "a9afb7", "eef1f4"), name)


@item("bubble")
def _(p, name):
    d = np.hypot(p.x - 8, p.y - 8)
    p.put(smooth(5.6, 5.2, d), ramp(0.3 + 0.10 * d, "2f7fd8", "8fd0ff"), 0), p.oval(6.2, 5.8, 1.3, 1.0, "ffffff", light=0, height=0.4)
