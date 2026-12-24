"""Glass, wool, ceramics, metal, furniture."""
import numpy as np

from core import *
from rock import ROCK, bricks_layout, stone
from wood import board, metal_bit, planks

COLOURS = {"white": "e9ecec", "light_gray": "9a9a94", "gray": "4a5054", "black": "1b1c21", "brown": "74492a", "red": "a32a24", "orange": "e8761a", "yellow": "f3c02c",
           "lime": "7cbb1e", "green": "56701c", "cyan": "168a93", "light_blue": "45aeda", "blue": "33409c", "purple": "7a2ca8", "magenta": "bb48b0", "pink": "ec8fae"}


def shades(c, dark=0.55, light=1.32):
    c = rgb(c)
    return np.clip(c * dark, 0, 1), c, np.clip(c * light + 0.03, 0, 1)


def tone(t, c, dark=0.55, light=1.32):
    d, m, l = shades(c, dark, light)
    t = np.clip(t, 0, 1)
    return np.where((t < 0.5)[..., None], mix(d, m, t * 2), mix(m, l, t * 2 - 1))


def wool(c):
    """short curled fibres, lying every which way"""
    r = np.random.default_rng(61)
    x, y = X * T, Y * T
    t, h = 0.40 + 0.10 * fbm(4, octaves=3, seed=61), np.zeros((S, S))
    for i in range(110):
        cx, cy, size, start, sweep = r.random() * T, r.random() * T, 1.0 + 1.5 * r.random(), r.random() * 2 * np.pi, 1.6 + 1.6 * r.random()
        dx, dy = (x - cx + T / 2) % T - T / 2, (y - cy + T / 2) % T - T / 2
        off = np.abs(np.hypot(dx, dy) - size)
        along = (np.arctan2(dy, dx) - start) % (2 * np.pi)
        fibre = smooth(0.62, 0.15, off) * smooth(sweep, sweep - 0.4, along) * smooth(0, 0.3, along)
        t = mix(t, 0.38 + 0.34 * r.random() + 0.10 * smooth(0.4, 0.0, off), fibre)
        h = mix(h, 0.5 + 0.5 * r.random(), fibre)
    return Material(tone(t + 0.05 * grain(63), c, 0.70, 1.20), 0.7 * h, 0.05, skin=0.3, porous=0.8)


def concrete(c):
    n = fbm(5, octaves=4, seed=64)
    pore = cells(9, seed=65, jitter=1.0)
    hole = smooth(0.14, 0.06, pore.d1) * (pore.value(66) > 0.72)
    return Material(tone(0.50 + 0.12 * n + 0.03 * grain(67) - 0.2 * hole, c), 0.12 * n - 0.35 * hole, 0.24 + 0.05 * n, porous=0.4)


def terracotta(c):
    base = mix(rgb(c), rgb("9d5f41"), 0.52) * 0.94
    n, m = fbm(4, octaves=4, seed=68), noise(2, 11, seed=69)
    return Material(tone(0.5 + 0.20 * n + 0.10 * m + 0.05 * grain(70), "%02x%02x%02x" % tuple(int(v * 255) for v in np.clip(base, 0, 1))), 0.3 * n + 0.15 * m, 0.14, porous=0.9)


def glazed(name, c):
    """tiles: every colour has its own ornament, and four of them turned form a larger figure"""
    k = list(COLOURS).index(name)
    x, y = X * T, Y * T
    d1, d2 = np.hypot(x, y), np.hypot(x - 16, y - 16)
    r, a = np.hypot(x - 8, y - 8), np.arctan2(y - 8, x - 8)
    line = [smooth(0.7, 0.3, np.abs(d1 - 11)) + smooth(0.6, 0.2, np.abs(d1 - 7)), smooth(0.7, 0.3, np.abs(np.abs(x - 8) + np.abs(y - 8) - 6)), smooth(0.7, 0.3, np.abs(x - y)) * (d1 < 18) + smooth(0.6, 0.2, np.abs(d2 - 6)),
            smooth(0.6, 0.2, np.abs(r - 5 - 1.4 * np.cos(4 * a)))][k % 4]
    fill = [(d1 < 7), (np.abs(x - 8) + np.abs(y - 8) < 3.4), (d2 < 6), (r < 2.8 + 1.0 * np.cos(4 * a))][k % 4].astype(float)
    other = rgb(("f2ead8", "f2c14a", "2c4d8f", "f2ead8", "e6d2a6", "f4d9b0", "f2ead8", "a8501c")[(k * 3 + k // 4) % 8])
    dark = shades(c, 0.42)[0]
    n = fbm(3, octaves=3, seed=71 + k)
    col = tone(0.52 + 0.14 * n, c)
    col = mix(col, other * (1 + 0.08 * n)[..., None], blur(fill, 1.2))
    col = mix(col, dark, np.clip(line, 0, 1))
    edge = smooth(0.8, 0.2, np.minimum(np.minimum(x, 16 - x), np.minimum(y, 16 - y)))
    return Material(col * (1 - 0.35 * edge)[..., None], 0.12 * n - 0.25 * np.clip(line, 0, 1) - 0.5 * edge, 0.86 + 0.05 * n, f0=0.05, porous=0.0, shade=0.2)


def pane_of(c=None):
    x, y = X * T, Y * T
    d = np.minimum(np.minimum(x, 16 - x), np.minimum(y, 16 - y))
    rim = smooth(0.95, 0.65, d)
    streak = smooth(0.8, 0.3, np.abs(x + y - 9.5)) * smooth(2, 4, d) + smooth(0.5, 0.15, np.abs(x + y - 12.2)) * smooth(2, 4, d)
    if c is None:
        col = mix(np.broadcast_to(rgb("d4e7ec"), (S, S, 3)), rgb("f4fbfd"), np.clip(rim + streak, 0, 1))
        alpha = 0.10 + 0.72 * rim + 0.38 * np.clip(streak, 0, 1)
    else:
        n = fbm(3, octaves=3, seed=72)
        col = mix(tone(0.55 + 0.16 * n, c, 0.7, 1.3), shades(c)[2], np.clip(0.8 * rim + 0.7 * streak, 0, 1))
        alpha = 0.50 + 0.35 * rim + 0.18 * np.clip(streak, 0, 1)
    return Material(col, 0.5 * rim, 0.97, f0=0.045, porous=0.0, alpha=np.clip(alpha, 0, 1), shade=0.1, crisp=0.2)


for _n, _c in COLOURS.items():
    define(_n + "_wool", lambda c=_c: wool(c))
    define(_n + "_concrete", lambda c=_c: concrete(c))
    define(_n + "_terracotta", lambda c=_c: terracotta(c))
    define(_n + "_glazed_terracotta", lambda n=_n, c=_c: glazed(n, c))
    define(_n + "_stained_glass", lambda c=_c: pane_of(c))
define("glass", lambda: pane_of())


@texture("terracotta")
def plain_terracotta(name):
    n, m = fbm(4, octaves=4, seed=68), noise(2, 11, seed=69)
    return Material(ramp(0.5 + 0.24 * n + 0.14 * m + 0.05 * grain(70), "7d4630", "985b3f", "ad7052", "be8566"), 0.3 * n + 0.15 * m, 0.14, porous=0.9)


@texture("iron_bars")
def iron_bars(name):
    p = Paint(1)
    for x in (2, 8, 14):
        p.line([(x, -1), (x, 17)], 0.85, 0.85, "6b6f76", bulge=0.8, gloss=0.55, metal=1.0)
        p.line([(x - 0.35, -1), (x - 0.35, 17)], 0.2, 0.2, "a5aab2", height=0.9, gloss=0.6, metal=1.0)
    for y in (3.2, 12.8):
        p.line([(-1, y), (17, y)], 0.75, 0.75, "5a5e65", bulge=0.8, gloss=0.5, metal=1.0, height=0.5)
    return p.speckle(0.10).material()


# --- beds -------------------------------------------------------------------------------------------------------------
def quilt(c):
    x, y = X * T, Y * T
    q = np.minimum(np.abs((x + y) % 5.333 - 2.667), np.abs((x - y) % 5.333 - 2.667))
    puff = smooth(0.0, 1.6, q)
    n = noise(24, seed=73)
    t = 0.26 + 0.34 * puff + 0.10 * n + 0.06 * grain(74)
    return Material(tone(t, c, 0.6, 1.2), 1.0 * puff + 0.15 * n, 0.12, skin=0.25, porous=0.7)


for _n, _c in COLOURS.items():
    define(_n + "_bed", lambda c=_c: quilt(c))


@texture("bed_head")
def bed_head(name):
    x, y = X * T - 8, Y * T - 8
    r = (np.abs(x / 6.4) ** 4 + np.abs(y / 6.4) ** 4) ** 0.25
    m = smooth(1.03, 0.95, r)
    fold = noise(3, seed=75) * 0.5 + 0.5 * noise(6, seed=76)
    sheet = ramp(0.45 + 0.2 * noise(8, seed=77), "b9b6ac", "d6d3c9", "e8e6de")
    pillow = ramp(0.80 - 0.45 * r ** 3 + 0.16 * fold, "a9acb2", "dadcdf", "f7f7f5", "ffffff")
    return Material(mix(sheet * (1 - 0.35 * smooth(1.35, 1.0, r))[..., None], pillow, m), 1.6 * m * (1 - r ** 3) + 0.2 * fold, 0.1, skin=0.3, porous=0.7)


@texture("bed_side")
def bed_side(name):
    p = Paint(2)
    p.put(np.ones((S, S)), ramp(0.55 + 0.4 * noise(12, 2, seed=78), "b9b6ac", "dcd9d0", "f1efe8"), 0.2 * noise(12, 2, seed=78), gloss=0.1, skin=0.2)
    board(p, "oak", -1, 10.4, 17, 13.2, 79, along="x", raise_=0.7)
    for x in (0, 13):
        board(p, "oak", x, 12.6, x + 3, 17, 80 + x, raise_=0.8)
    return p.material(sprite=False)


# --- furniture --------------------------------------------------------------------------------------------------------
@texture("bookshelf")
def bookshelf(name):
    p, r = Paint(3), np.random.default_rng(8)
    p.put(np.ones((S, S)), np.broadcast_to(rgb("20150d"), (S, S, 3)), 0.0, gloss=0.1)
    for shelf in (1.3, 8.6):
        x = 1.0
        while x < 14.6:
            w = r.choice([1.0, 1.0, 1.5, 2.0])
            top = shelf + r.random() * 1.8
            c = rgb(("7c2a22", "2c4a6e", "3f5f34", "8d6a35", "5a3560", "a58d62", "33524f", "8a4326")[r.integers(8)])
            p.poly([(x, top), (min(x + w, 15), top), (min(x + w, 15), shelf + 6.0), (x, shelf + 6.0)], c, light=0.0, height=0.8 + 0.4 * r.random(), gloss=0.25, bulge=0.3)
            p.line([(x + 0.1, top + 1.1), (min(x + w, 15) - 0.1, top + 1.1)], 0.22, 0.22, "d9b458", height=1.2, gloss=0.5)
            x += w
    for y in (-0.6, 7.1, 14.8):
        board(p, "oak", -1, y, 17, y + 1.7, int(90 + y), along="x", raise_=1.6)
    for x in (-1, 15.2):
        board(p, "oak", x, -1, x + 1.9, 17, int(94 + x), raise_=1.6)
    return p.material(sprite=False)


@texture("hay_side", "hay_top")
def hay(name):
    s = seed_of(name)
    if name.endswith("top"):
        c = cells(12, seed=s, jitter=1.0)
        t = 0.25 + 0.6 * c.value(s + 1) - 0.3 * smooth(0.18, 0.05, c.edge)
        return Material(ramp(t, "6b4f16", "a5822a", "d0ab44", "ecd278"), 0.7 * c.value(s + 2), 0.12, porous=0.8)
    n = 0.6 * noise(3, 18, seed=s) + 0.4 * noise(5, 30, seed=s + 1)
    rope = smooth(0.9, 0.5, np.abs((X * T - 4) % 8 - 0.0)) + smooth(0.9, 0.5, 8 - np.abs((X * T - 4) % 8))
    rope = np.clip(rope, 0, 1)
    twist = 0.5 + 0.5 * np.sin((X + Y) * T * 2.6)
    c = mix(ramp(0.5 + 0.5 * n + 0.06 * grain(s), "7a5b1c", "ad8a32", "d3b04c", "ecd47e"), ramp(twist, "5c4322", "94713c"), rope)
    return Material(c, 0.6 * n * (1 - rope) - 0.4 * rope + 0.3 * twist * rope, 0.12, porous=0.8)


def metal_block(kind, tones, gloss):
    s = seed_of(kind)
    x, y = X * T, Y * T
    d = np.minimum(np.minimum(x, 16 - x), np.minimum(y, 16 - y))
    seam = smooth(0.7, 0.25, np.abs(d - 2.0))
    bevel = smooth(0.0, 1.0, d)
    n = fbm(3, 9, octaves=3, seed=s) * 0.6 + 0.4 * noise(2, 26, seed=s + 1)
    bolt = np.zeros((S, S))
    for bx in (3.9, 12.1):
        for by in (3.9, 12.1):
            bolt = np.maximum(bolt, smooth(0.8, 0.45, np.hypot(x - bx, y - by)))
    t = 0.55 + 0.16 * n + 0.22 * (1 - (x + y) / 16) * 0.5 - 0.34 * seam + 0.2 * bolt - 0.15 * (1 - bevel)
    c = ramp(t, *tones)
    if kind == "copper":
        c = mix(c, rgb("58a184"), smooth(0.05, 0.5, fbm(4, octaves=3, seed=s + 5)) * 0.35 * (1 + seam))
    return Material(c, 0.8 * bevel - 0.7 * seam + 0.6 * bolt + 0.06 * n, gloss + 0.08 * n, metal=np.ones((S, S)), metal_kind=kind, porous=0, shade=0.25)


define("copper_block", lambda: metal_block("copper", ("6e351d", "b0603a", "dc8a5c", "f7bb90"), 0.70))
define("iron_block", lambda: metal_block("iron", ("8b8b8e", "b9b9ba", "d8d8d6", "f2f2ef"), 0.72))
define("gold_block", lambda: metal_block("gold", ("a8761a", "e0ac32", "f8d358", "fff0a4"), 0.80))


@texture("diamond_block")
def diamond_block(name):
    x, y = X * T, Y * T
    d = np.minimum(np.minimum(x, 16 - x), np.minimum(y, 16 - y))
    c = cells(4, seed=5, jitter=0.9)
    a = c.value(6) * 6.28
    f = np.cos(a) * c.dx + np.sin(a) * c.dy
    seam = smooth(0.7, 0.25, np.abs(d - 1.6))
    t = 0.52 + 0.36 * f + 0.24 * (c.value(7) - 0.5) - 0.3 * seam
    return Material(ramp(t, "2b9aa0", "5fd2d2", "9cf0ec", "effffd"), 0.9 * f - 0.6 * seam, 0.95, f0=0.17, porous=0, shade=0.15, skin=0.25)


@texture("crafting_table_top", "crafting_table_side", "crafting_table_front")
def crafting_table(name):
    p, x, y = Paint(6), X * T, Y * T
    base = planks("oak_planks")
    c = base.color * (0.92 if name.endswith("top") else 0.80)
    p.put(np.ones((S, S)), c, base.height, gloss=0.3)
    if name.endswith("top"):
        for a in (0.0, 14.4):
            board(p, "spruce", a, -1, a + 1.6, 17, 100 + int(a), raise_=0.8)
            board(p, "spruce", -1, a, 17, a + 1.6, 102 + int(a), along="x", raise_=0.8)
        for a in (6.0, 10.0):
            p.line([(a, 2.4), (a, 13.6)], 0.26, 0.26, "3c2916", height=-0.5)
            p.line([(2.4, a), (13.6, a)], 0.26, 0.26, "3c2916", height=-0.5)
        p.line([(3.0, 12.6), (5.4, 10.2)], 0.4, 0.4, "8a6236", height=0.8)      # a chisel left lying about
        p.line([(5.4, 10.2), (7.2, 8.4)], 0.45, 0.35, "c9ced6", height=0.8, gloss=0.7, metal=1.0)
    else:
        board(p, "spruce", -1, -1, 17, 2.6, 104, along="x", raise_=1.0)
        for a in (0.0, 13.6):
            board(p, "spruce", a, 2.0, a + 2.4, 17, 105 + int(a), raise_=0.9)
        if name.endswith("front"):      # a saw and a hammer on the wall
            p.poly([(4.0, 5.2), (11.8, 4.6), (11.8, 6.4), (4.0, 7.8)], "bcc2ca", height=1.2, gloss=0.65, metal=1.0)
            p.poly([(10.8, 4.0), (13.0, 4.0), (13.0, 7.4), (10.8, 7.4)], "6f4a28", height=1.6)
            p.line([(5.0, 14.6), (8.6, 11.0)], 0.5, 0.5, "8c653a", height=1.2)
            p.poly([(7.2, 9.8), (9.0, 8.8), (11.0, 11.4), (9.6, 12.6)], "8b9098", height=1.6, gloss=0.6, metal=1.0)
        else:                           # tongs
            p.line([(5.2, 4.4), (8.2, 9.2), (6.2, 14.0)], 0.42, 0.42, "777c84", height=1.2, gloss=0.55, metal=1.0)
            p.line([(10.8, 4.4), (7.8, 9.2), (9.8, 14.0)], 0.42, 0.42, "8d929a", height=1.4, gloss=0.55, metal=1.0)
    return p.material(sprite=False)


@texture("furnace_side", "furnace_top", "furnace_front", "furnace_front_lit")
def furnace(name):
    s = seed_of("furnace")
    p = Paint(7)
    inside, bevel, number, _ = bricks_layout(3, 2, gap=0.4, wobble=0.3, seed=s)
    color, h, gloss = stone(s)
    t = 0.80 + 0.3 * np.random.default_rng(s).random(6)[number]
    c = mix(rgb("3f3d3a"), color * t[..., None] * rgb("e6e3df"), inside)
    p.put(np.ones((S, S)), c, mix(-0.7, 0.4 * h + 0.6 * bevel, inside), gloss=0.24)
    x, y = p.x, p.y
    if name == "furnace_top":
        r = np.maximum(np.abs(x - 8), np.abs(y - 8))
        p.put(smooth(4.6, 4.3, r), ramp(0.5 + 0.4 * noise(5, seed=s), "1f1d1c", "35322f"), -1.2)
        for k in (5.6, 8, 10.4):
            p.line([(k, 3.8), (k, 12.2)], 0.42, 0.42, "6e7278", bulge=0.8, gloss=0.5, metal=1.0)
    elif name.startswith("furnace_front"):
        lit = name.endswith("lit")
        arch = np.minimum(np.minimum(x - 2.8, 13.2 - x), np.minimum(14.2 - y, 6.4 - np.hypot((x - 8) * 0.95, np.minimum(y - 9.6, 0) * 1.35)))
        p.put(smooth(-1.0, -0.7, arch), ramp(0.5 + 0.45 * noise(7, seed=s + 3), "5c5a57", "8a8782"), 0.9, gloss=0.25)
        n = fbm(5, octaves=3, seed=s + 4)
        if lit:
            heat = np.clip(0.30 + 0.085 * (y - 5.5) + 0.45 * n, 0, 1)
            p.put(smooth(-0.1, 0.2, arch), ramp(heat, "3a0d06", "b8380a", "ff8a1e", "ffe27a"), -1.4, glow=np.clip(heat * 1.1, 0, 1))
        else:
            p.put(smooth(-0.1, 0.2, arch), ramp(0.35 + 0.4 * n + 0.03 * (y - 6), "0f0e0e", "1f1c1a", "38322d"), -1.4, gloss=0.08)
        for k in (4.8, 8.0, 11.2):
            p.line([(k, 9.6), (k, 14.4)], 0.40, 0.40, "4c4f55", bulge=0.8, gloss=0.5, metal=1.0, height=-0.2)
        p.line([(2.8, 9.6), (13.2, 9.6)], 0.40, 0.40, "5b5f66", bulge=0.8, gloss=0.5, metal=1.0, height=-0.1)
    return p.material(sprite=False)


@texture("chest_side", "chest_top", "chest_front")
def chest(name):
    p = Paint(8)
    p.put(np.ones((S, S)), np.broadcast_to(rgb("3a2614"), (S, S, 3)), 0.0)
    if name.endswith("top"):
        for i in range(4):
            board(p, "oak", 1, 1 + i * 3.5, 15, 4.5 + i * 3.5, 110 + i, along="x", tone=0.92 + 0.05 * (i % 2))
    else:
        for y0, y1 in ((2, 4.6), (4.6, 7.0), (7.6, 10.4), (10.4, 13.2), (13.2, 16)):
            board(p, "oak", 1, y0, 15, y1, int(115 + y0), along="x", tone=0.90 + 0.06 * (int(y0) % 2))
        p.line([(1, 7.3), (15, 7.3)], 0.32, 0.32, "1d120a", height=-0.6)
    y0 = 1 if name.endswith("top") else 2
    for x in (1.0, 13.0):
        metal_bit(p, x, y0, x + 2.0, 16)
    if name.endswith("top"):
        metal_bit(p, 1, 1, 15, 2.6), metal_bit(p, 1, 13.4, 15, 15)
    else:
        metal_bit(p, 1, 2, 15, 3.4), metal_bit(p, 1, 14.6, 15, 16)
        for x in (2, 14):
            for y in (2.7, 6, 9.4, 12.4, 15.3):
                p.oval(x, y, 0.5, 0.5, "c4c9d0", height=1.9, gloss=0.6, metal=1.0)
    if name.endswith("front"):
        p.poly([(6.4, 5.6), (9.6, 5.6), (9.6, 10.0), (6.4, 10.0)], "d6a83e", light=0.25, height=2.0, gloss=0.75, f0=0.7, bulge=0.4)
        p.oval(8, 7.5, 0.55, 0.55, "221509", height=1.6), p.line([(8, 7.6), (8, 9.0)], 0.28, 0.36, "221509", height=1.6)
    return p.material(sprite=False)


@texture("torch")
def torch(name):
    p = Paint(9)
    p.poly([(7, 8), (9, 8), (9, 16), (7, 16)], "7a5730", light=0.5, bulge=0.4, gloss=0.2)
    for y in (10, 12.5, 15):
        p.line([(7, y), (9, y - 0.8)], 0.22, 0.22, "553a1e", height=0.4)
    p.poly([(7, 6), (9, 6), (9, 8.4), (7, 8.4)], "ffb43a", height=0.5, glow=0.95)
    p.poly([(7, 6), (9, 6), (9, 7.1), (7, 7.1)], "fff2b0", height=0.6, glow=1.0)
    return p.material()


@texture("lantern")
def lantern(name):
    p = Paint(10)
    p.poly([(5, 5), (11, 5), (11, 16), (5, 16)], "2b2d33", height=0.2, gloss=0.5, metal=1.0)
    p.poly([(5.9, 10.1), (10.1, 10.1), (10.1, 14.8), (5.9, 14.8)], "ffb64a", height=0.0, glow=0.9, gloss=0.85)
    p.oval(8, 12.6, 1.35, 1.9, "fff3c0", light=0, height=0.1, glow=1.0)
    p.line([(8, 10), (8, 15)], 0.22, 0.22, "2b2d33", height=0.5, metal=1.0)
    p.line([(5, 9.5), (11, 9.5)], 0.5, 0.5, "5d6169", height=0.8, gloss=0.6, metal=1.0)
    p.line([(5, 15.4), (11, 15.4)], 0.5, 0.5, "4a4e55", height=0.8, gloss=0.6, metal=1.0)
    p.poly([(5, 5), (11, 5), (11, 8.8), (5, 8.8)], "565a62", light=0.4, height=0.8, gloss=0.55, metal=1.0, bulge=0.3)
    p.poly([(7, 0), (9, 0), (9, 6), (7, 6)], "464a51", light=0.3, height=0.8, gloss=0.55, metal=1.0)
    return p.material()


@texture("ladder")
def ladder(name):
    p = Paint(11)
    for y in (0.8, 4.8, 8.8, 12.8):
        board(p, "oak", 1, y, 15, y + 1.9, int(120 + y), along="x", tone=0.86)
    for x in (1.2, 12.6):
        board(p, "oak", x, -1, x + 2.2, 17, int(124 + x), raise_=1.2)
    return p.material()


@texture("tnt_side", "tnt_top", "tnt_bottom")
def tnt(name):
    p, x, y = Paint(12), X * T, Y * T
    if name.endswith("side"):
        u = (x % 4) - 2
        stick = np.sqrt(np.clip(1 - (u / 2.0) ** 2, 0, 1))
        c = tone(0.18 + 0.52 * stick - 0.08 * u + 0.08 * noise(8, seed=12), "b32a1e")
        p.put(np.ones((S, S)), c, 1.2 * stick, gloss=0.2)
        p.poly([(-1, 5.2), (17, 5.2), (17, 10.8), (-1, 10.8)], "d8cdb0", height=1.0, gloss=0.1)
        for x0, letter in ((1.6, "T"), (6.4, "N"), (11.2, "T")):
            if letter == "T":
                p.line([(x0, 6.5), (x0 + 3.2, 6.5)], 0.45, 0.45, "2a211a", height=0.6), p.line([(x0 + 1.6, 6.5), (x0 + 1.6, 9.6)], 0.45, 0.45, "2a211a", height=0.6)
            else:
                p.line([(x0, 9.6), (x0, 6.5), (x0 + 3.2, 9.6), (x0 + 3.2, 6.5)], 0.42, 0.42, "2a211a", height=0.6)
    else:
        u, v = (x % 4) - 2, (y % 4) - 2
        d = np.hypot(u, v)
        c = mix(rgb("3b1410"), tone(0.62 - 0.2 * smooth(1.2, 1.9, d) + 0.05 * noise(9, seed=13), "b32a1e"), smooth(2.0, 1.75, d))
        p.put(np.ones((S, S)), mix(c, rgb("cbbd9c"), smooth(1.15, 0.95, d) * 0.85), 1.0 * smooth(2.0, 1.4, d), gloss=0.15)
        if name.endswith("top"):
            for a in (2, 6, 10, 14):
                for b in (2, 6, 10, 14):
                    p.oval(a, b, 0.42, 0.42, "26221f", height=1.2)
            p.curve((8, 8), (10.5, 5.5), (9, 3), 0.3, 0.25, "6d6a62", "a5a196", height=1.6)
    return p.material(sprite=False)


@texture("crystal_lamp")
def lamp(name):
    p, x, y = Paint(13), X * T, Y * T
    c = cells(4, seed=13, jitter=0.6)
    f = 0.5 + 0.4 * (c.dx + c.dy) + 0.3 * (c.value(14) - 0.5)
    p.put(np.ones((S, S)), ramp(0.35 + 0.6 * f, "e8b878", "ffdf9c", "fff6da", "ffffff"), 0.5 * f, gloss=0.9, glow=0.78 + 0.2 * np.clip(f, 0, 1), skin=0.8)
    for a in (0.7, 15.3):
        p.line([(a, -1), (a, 17)], 0.85, 0.85, "8a6236", height=1.0, gloss=0.55, f0=0.6), p.line([(-1, a), (17, a)], 0.85, 0.85, "9b7040", height=1.0, gloss=0.55, f0=0.6)
    p.line([(8, 0), (8, 16)], 0.36, 0.36, "7a5630", height=0.7, gloss=0.5, f0=0.6), p.line([(0, 8), (16, 8)], 0.36, 0.36, "7a5630", height=0.7, gloss=0.5, f0=0.6)
    return p.material(sprite=False, shade=0.15)


@texture("campfire")
def campfire(name):
    p = Paint(14)
    p.put(np.ones((S, S)), ramp(0.5 + 0.4 * fbm(5, octaves=3, seed=14), "1f1a18", "3a322d", "57504a"), 0.0, gloss=0.05)
    for a in (0.3, 1.35, 2.4):
        dx, dy = np.cos(a) * 7, np.sin(a) * 7
        p.line([(8 - dx, 8 - dy), (8 + dx, 8 + dy)], 1.2, 1.2, "5a3d22", bulge=0.8)
    p.oval(8, 8, 3.6, 3.6, "ff7a18", light=0, height=0.6, glow=0.85), p.oval(8, 8, 1.8, 1.8, "ffe07a", light=0, height=0.8, glow=1.0)
    return p.material(sprite=False)


# --- cracks shown while a block is being broken ------------------------------------------------------------------------
def damage(stage):
    p, r = Paint(15), np.random.default_rng(4)
    for i in range(9):
        a = i * 0.698 + r.random() * 0.4
        x, y = 8 + 0.6 * np.cos(a), 8 + 0.6 * np.sin(a)
        reach = (stage + 1.2) * (0.62 + 0.38 * r.random()) - 0.55 * (i % 3)
        pts = [(x, y)]
        while reach > 0:
            step = 1.2 + r.random()
            a += (r.random() - 0.5) * 1.3
            x, y = x + np.cos(a) * step, y + np.sin(a) * step
            pts.append((x, y))
            reach -= 1.0
            if reach > 1.5 and r.random() < 0.45:
                b = a + (0.9 if r.random() < 0.5 else -0.9)
                p.line([(x, y), (x + np.cos(b) * 2.2, y + np.sin(b) * 2.2)], 0.34, 0.2, "15120f")
        if len(pts) > 1:
            p.line(pts, 0.46, 0.24, "15120f")
    return p.material(cut=0.30)


for _i in range(10):
    define(f"destroy_{_i}", lambda i=_i: damage(i))


def smoke_puff():
    p, r = Paint(15), np.random.default_rng(11)
    for _ in range(46):
        a, rr = r.random() * 6.283, r.random() ** 0.6 * 5.2
        p.oval(8.0 + rr * np.cos(a), 8.0 + rr * np.sin(a) * 0.9, r.uniform(0.8, 2.0), r.uniform(0.7, 1.3), "ffffff")
    return p.material(cut=0.0)


def rain_drop():
    p, r = Paint(15), np.random.default_rng(7)
    p.line([(8.0, 0.5), (8.0, 9.0)], 0.5, 0.3, "dfeaf5")
    p.oval(8.0, 11.5, 1.3, 1.2, "dfeaf5")
    p.oval(8.0, 13.5, 0.9, 0.8, "ffffff")
    return p.material(cut=0.0)


define("smoke", smoke_puff)
define("raindrop", rain_drop)
