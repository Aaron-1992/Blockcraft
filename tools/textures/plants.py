"""Everything that grows: grass, flowers, crops, mushrooms, corals."""
import numpy as np

from core import *

STEM = ("35591f", "5f8a34", "93b956")
UP = -np.pi / 2


def rnd(name):
    return np.random.default_rng(seed_of(name))


def blades(p, r, n, height, tones, spread=7.0, lean=3.0, width=0.62, base=16.6, middle=8.0):
    """a tuft of grass, the front ones brighter"""
    for i in range(n):
        x = middle + (r.random() * 2 - 1) * spread
        h = height * (0.55 + 0.45 * r.random()) * (1 - 0.35 * abs(x - middle) / max(spread, 1))
        dx = (r.random() * 2 - 1) * lean + (x - middle) * 0.25
        t = i / n
        c0, c1 = ramp(np.array([[0.05 + 0.45 * t]]), *tones)[0, 0], ramp(np.array([[0.45 + 0.5 * t]]), *tones)[0, 0]
        p.curve((x, base), (x + dx * 0.15, base - h * 0.62), (x + dx, base - h), width, 0.16, c0, c1, bulge=0.3, height=0.6 * t, gloss=0.28, skin=0.6)
    return p


GRASS = ("4a5240", "77806a", "a9b295", "dee4c8")


@texture("short_grass")
def short_grass(name):
    return blades(Paint(seed_of(name)), rnd(name), 26, 11.5, GRASS).material()


@texture("tall_grass_bottom", "tall_grass_top")
def tall_grass(name):
    s = "tall_grass"
    p = blades(Paint(seed_of(s)), rnd(s), 24, 26.0, GRASS, 6.2, 5.0, 0.66, base=16.6 if name.endswith("bottom") else 32.6)
    r = rnd(s + "seed")
    if name.endswith("top"):
        for x, y in ((5, 3), (10.6, 1.6), (8, 5.5)):
            for k in range(6):
                p.oval(x + (k % 2) * 0.8 - 0.4, y + k * 0.75, 0.42, 0.5, "d9dcae", height=0.9)
    return p.material()


@texture("dry_grass")
def dry_grass(name):
    return blades(Paint(seed_of(name)), rnd(name), 24, 11.0, ("6e5a2e", "9a8144", "c2a964", "e4d294"), lean=4.0).material()


def fronds(p, base, height, tones, seed, n=5):
    r = np.random.default_rng(seed)
    order = sorted(range(n), key=lambda i: -abs(i - (n - 1) / 2))
    for q, i in enumerate(order):
        u = (i - (n - 1) / 2) / ((n - 1) / 2)
        a, b, c = np.array([8.0, base]), np.array([8 + u * 3.2, base - height * 0.75]), np.array([8 + u * 7.0, base - height * (0.98 - 0.42 * abs(u)) + r.random()])
        t0 = 0.12 + 0.62 * q / n
        c0, c1 = ramp(np.array([[t0]]), *tones)[0, 0], ramp(np.array([[min(1, t0 + 0.3)]]), *tones)[0, 0]
        p.curve(a, b, c, 0.34, 0.16, c0, c1, height=0.1 * q)
        for t in np.linspace(0.22, 0.98, 11):
            m = a * (1 - t) ** 2 + b * 2 * t * (1 - t) + c * t * t
            d = 2 * (b - a) * (1 - t) + 2 * (c - b) * t
            ang = np.arctan2(d[1], d[0])
            for side in (-1, 1):
                p.leaf(m[0], m[1], ang + side * 1.05, 1.9 * (1.05 - t) + 0.5, 0.30, c0 * (0.8 + 0.2 * side), c1, height=0.1 * q, gloss=0.3, skin=0.6)
    return p


@texture("fern")
def fern(name):
    return fronds(Paint(1), 16.4, 13.0, GRASS, seed_of(name)).material()


@texture("large_fern_bottom", "large_fern_top")
def large_fern(name):
    return fronds(Paint(2), 16.4 if name.endswith("bottom") else 32.4, 27.0, GRASS, seed_of("large_fern"), 7).material()


@texture("dead_bush")
def dead_bush(name):
    p, r = Paint(3), rnd(name)

    def twig(x, y, a, l, w, k):
        x1, y1 = x + np.cos(a) * l, y + np.sin(a) * l
        p.line([(x, y), (x1, y1)], w, w * 0.7, "6b4b2c" if k > 1 else "7f5d38", "9a774c")
        if k:
            for da in (-0.55, 0.5):
                twig(x1, y1, a + da * (0.7 + 0.6 * r.random()), l * 0.72, w * 0.72, k - 1)
    for a in (-0.7, -0.1, 0.55):
        twig(8, 16.4, UP + a, 5.0, 0.52, 3)
    return p.material()


@texture("reeds")
def reeds(name):
    p, r = Paint(4), rnd(name)
    for i, x in enumerate((2.4, 5.2, 8.0, 10.8, 13.4)):
        dx, top = (r.random() - 0.5) * 1.6, 0.5 + r.random() * 2.2
        p.line([(x, 16.6), (x + dx * 0.4, 8), (x + dx, top)], 0.52, 0.34, "5f7a3a", "a3ba62", height=0.2 * (i % 2), skin=0.3)
        if i % 2 == 0:
            p.oval(x + dx, top + 2.0, 0.85, 2.0, "6a4426", height=0.6, bulge=0.8)
            p.line([(x + dx, top), (x + dx, top - 1.6)], 0.2, 0.12, "c8b67c")
        y = 6 + r.random() * 6
        side = 1 if i % 2 else -1
        p.curve((x, y + 4), (x + side * 1.2, y), (x + side * 3.4, y - 1.4), 0.42, 0.15, "6f8b41", "b4c873", skin=0.5)
    return p.material()


@texture("bamboo")
def bamboo(name):
    p = Paint(5)
    r = np.abs(p.x - 8) / 1.45
    node = smooth(0.45, 0.1, np.abs((p.y % 5.33) - 1.0))
    t = 0.62 + 0.30 * (8 - p.x) / 1.45 * 0.6 + 0.08 * noise(3, 9, seed=5) - 0.30 * node
    p.put(np.clip((1.45 + 0.25 * node - np.abs(p.x - 8)) * K / 1.4 + 0.5, 0, 1), ramp(t, "4f6a24", "7fa03c", "b0c95e", "dbe79a"), 1.2 * np.sqrt(np.clip(1 - r * r, 0, 1)) + 0.4 * node, gloss=0.6)
    for x, y, a in ((9, 1.2, -0.5), (7, 6.4, np.pi + 0.45), (9, 11.6, -0.35)):
        for da, l in ((0, 5.0), (0.7, 3.6), (-0.6, 3.4)):
            p.leaf(x, y, a + da, l, 0.62, "5a8a2c", "a5cc5c", gloss=0.4, skin=0.6, height=0.8)
    return p.material()


@texture("cactus_side", "cactus_top")
def cactus(name):
    s = seed_of(name)
    if name.endswith("top"):
        a, d = np.arctan2(Y - 0.5, X - 0.5), np.hypot(X - 0.5, Y - 0.5) * T
        rib = np.cos(a * 8)
        t = 0.52 + 0.26 * rib * smooth(1, 5, d) + 0.12 * noise(6, seed=s) - 0.25 * smooth(6.2, 7.6, np.maximum(np.abs(X - 0.5), np.abs(Y - 0.5)) * T)
        c = mix(ramp(t, "24451c", "3f6d2b", "639440", "9cc06a"), rgb("e9e0b8"), smooth(1.6, 0.8, d) * 0.6)
        return Material(c, 0.8 * rib * smooth(1, 5, d) - 0.1 * d, 0.45, skin=0.3)
    rib = np.cos((X * T - 1) / 14 * 2 * np.pi * 4)
    c = ramp(0.45 + 0.33 * rib + 0.10 * fbm(4, 3, octaves=3, seed=s), "1f3f1b", "3a6829", "5d8f3c", "93ba61")
    h = 1.0 * rib
    for i in range(4):
        for k in range(4):
            x, y = 1.1 + i * 3.5, 2 + k * 4 + 2 * (i % 2)
            dx, dy = (X * T - x + 8) % 16 - 8, (Y * T - y + 8) % 16 - 8
            star = np.maximum(smooth(0.32, 0.12, np.abs(dx - dy)) * smooth(1.6, 1.0, np.hypot(dx, dy)), smooth(0.32, 0.12, np.abs(dx + dy)) * smooth(1.6, 1.0, np.hypot(dx, dy)))
            c, h = mix(c, rgb("f1e9c4"), star * 0.9), h + 0.5 * star
    return Material(c, h, 0.45, skin=0.3)


@texture("vine")
def vine(name):
    p, r = Paint(6, wrap=True), rnd(name)
    for i in range(5):
        x = 1.5 + i * 3.2
        pts = [(x + 1.1 * np.sin(y * np.pi / 8 + i), y) for y in np.linspace(0, 16, 9)]
        p.line(pts, 0.26, 0.26, "4e4a36", "5c5840")
        for y in np.arange(0, 16, 1.75):
            px = x + 1.1 * np.sin(y * np.pi / 8 + i)
            t = r.random()
            c0, c1 = ramp(np.array([[0.2 + 0.4 * t]]), *GRASS)[0, 0], ramp(np.array([[0.55 + 0.4 * t]]), *GRASS)[0, 0]
            p.leaf(px, y, (0.3 if int(y) % 2 else np.pi - 0.3) + r.random() * 0.8, 2.1, 0.85, c0, c1, vein=0.15, height=0.3 + 0.4 * t, gloss=0.35, skin=0.6)
    return p.material(tiles=True)


@texture("lily_pad")
def lily_pad(name):
    p = Paint(7)
    dx, dy = p.x - 8, p.y - 8
    d, a = np.hypot(dx, dy), np.arctan2(dy, dx)
    inside = np.clip((7.2 - d) * K / 1.4 + 0.5, 0, 1) * (1 - smooth(0.22, 0.12, np.abs(a - 0.6)) * (d > 0.8))
    veins = smooth(0.10, 0.0, np.abs(np.sin(a * 6 + 0.4))) * smooth(0.5, 2, d)
    t = 0.60 + 0.10 * noise(4, seed=7) + 0.22 * veins - 0.25 * smooth(5.6, 7.2, d)
    p.put(inside, ramp(t, *GRASS), 0.25 * veins + 0.8 * smooth(6.0, 7.1, d), gloss=0.72, skin=0.5)
    return p.material()


@texture("glow_vine", "glow_vine_berries")
def glow_vine(name):
    p, r = Paint(8), np.random.default_rng(88)
    for x in (4.5, 8.2, 11.8):
        p.line([(x + 0.8 * np.sin(y * np.pi / 8 + x), y) for y in np.linspace(-1, 17, 10)], 0.3, 0.3, "3f5a28", "4f6f30")
        for y in np.arange(0.4, 16, 2.1):
            px = x + 0.8 * np.sin(y * np.pi / 8 + x)
            p.leaf(px, y, (0.5 if int(y) % 2 else np.pi - 0.5) + r.random() * 0.6, 2.2, 0.62, "3f6b2a", "7fae48", skin=0.6, height=0.3, glow=0.04)
    if name.endswith("berries"):
        for x, y in ((3.4, 4.2), (6.4, 10.4), (9.4, 3.2), (10.4, 12.6), (13.2, 7.4)):
            p.oval(x, y, 1.05, 1.1, "ffb13c", light=0.35, glow=0.95, gloss=0.7, skin=0.9, height=0.8)
            p.oval(x - 0.35, y - 0.4, 0.3, 0.3, "fff0b8", glow=1.0, gloss=0.7, height=1.0)
    return p.material()


@texture("berry_bush_0", "berry_bush_1", "berry_bush_2")
def berry_bush(name):
    p, r = Paint(9), np.random.default_rng(99)
    stage = int(name[-1])
    size = (4.2, 6.2, 7.0)[stage]
    for a in (-0.7, -0.2, 0.3, 0.8):
        p.line([(8, 16.4), (8 + a * size * 0.8, 16 - size)], 0.35, 0.25, "5b4327", "77603a")
    for i in range((22, 46, 56)[stage]):
        a, d = r.random() * 2 * np.pi, r.random() ** 0.55
        x, y = 8 + np.cos(a) * d * size, 16 - size + np.sin(a) * d * size * 0.95
        t = i / 56
        p.leaf(x, min(y, 15.6), r.random() * 6.28, 2.3, 0.8, mix(rgb("1f4320"), rgb("3f7434"), t), mix(rgb("37652c"), rgb("7fae52"), t), vein=0.15, height=t, gloss=0.4, skin=0.5)
    if stage:
        for i in range(5 if stage == 1 else 12):
            a, d = r.random() * 2 * np.pi, r.random() ** 0.5
            x, y = 8 + np.cos(a) * d * size * 0.85, 16 - size + np.sin(a) * d * size * 0.75
            p.oval(x, y, 0.72, 0.72, "c21f38" if stage == 2 else "e8e2c8", light=0.4, height=1.2, gloss=0.75, skin=0.4)
    return p.material()


@texture("heather")
def heather(name):
    p, r = Paint(10), rnd(name)
    for i in range(15):
        x = 1.5 + 13 * i / 14 + r.random() - 0.5
        h, dx = 7 + 5.5 * r.random(), (r.random() - 0.5) * 3 + (x - 8) * 0.2
        p.curve((8 + (x - 8) * 0.6, 16.4), (x, 16 - h * 0.6), (x + dx, 16 - h), 0.3, 0.2, "4d5a34", "76834c")
        for k in np.linspace(0.42, 1.0, 7):
            px, py = 8 + (x - 8) * 0.6 * (1 - k) + (x + dx - 8) * k, 16.4 - h * k
            p.oval(px + (r.random() - 0.5) * 0.9, py, 0.48, 0.46, ("a5588f", "c27bb0", "8c467c")[r.integers(3)], height=0.6, skin=0.5)
    return p.material()


# --- flowers ----------------------------------------------------------------------------------------------------------
def stalk(p, x, y, base=16.4, x0=None, leaves_=2, seed=0, tones=STEM):
    r = np.random.default_rng(seed)
    x0 = x if x0 is None else x0
    p.curve((x0, base), (x0, (base + y) / 2), (x, y), 0.36, 0.28, tones[0], tones[1], skin=0.4)
    for i in range(leaves_):
        side = 1 if i % 2 else -1
        yy = base - 1.2 - i * 1.6 - r.random()
        p.leaf(x0, yy, UP + side * (0.75 + 0.3 * r.random()), 4.0 + r.random(), 0.62, tones[0], tones[2], vein=0.15, skin=0.5, height=0.2)


def petals(p, x, y, n, length, width, c0, c1, start=0.0, squash=1.0, **kw):
    for i in range(n):
        a = start + i * 2 * np.pi / n
        p.leaf(x, y, np.arctan2(np.sin(a) * squash, np.cos(a)), length * (np.hypot(np.cos(a), np.sin(a) * squash)), width, c0, c1, skin=0.6, height=0.6 + 0.02 * i, **kw)


def bell(p, x, y, w, h, c0, c1, open_=0.25):
    p.poly([(x - w * 0.6, y - h / 2), (x + w * 0.6, y - h / 2), (x + w, y + h / 2), (x - w, y + h / 2)], c0, light=0.25, height=0.9, skin=0.6, bulge=0.4)
    p.line([(x - w, y + h / 2), (x + w, y + h / 2)], open_, open_, c1, height=1.0, skin=0.6)


def tulip(p, x, y, dark, mid, light):
    for dx, a, c in ((-1.3, -0.35, dark), (1.3, 0.35, dark), (0, 0, mid)):
        p.leaf(x + dx * 0.5, y + 2.2, UP + a, 5.4, 1.35, c, light, vein=0.05, skin=0.6, height=0.8 + 0.3 * (dx == 0), gloss=0.35)


FLOWERS = {}


def flower(name):
    def reg(fn):
        FLOWERS[name] = fn
        TEXTURES[name] = lambda n: (lambda p: (fn(p), p.material())[1])(Paint(seed_of(n)))
        return fn
    return reg


@flower("poppy")
def _(p):
    stalk(p, 8.2, 6, seed=1)
    petals(p, 8.2, 5.2, 5, 3.6, 1.7, "8f1414", "e23a22", 0.3)
    p.oval(8.2, 5.2, 1.15, 1.05, "1f1a18", height=1.4)
    p.oval(8.0, 5.0, 0.4, 0.4, "6d7a3a", height=1.6)


@flower("dandelion")
def _(p):
    stalk(p, 7.8, 8, leaves_=4, seed=2)
    petals(p, 7.8, 7.2, 13, 3.2, 0.5, "e0a514", "ffe14a", 0.1, 0.85)
    petals(p, 7.8, 7.0, 9, 2.0, 0.5, "d99a10", "ffd430", 0.4, 0.85)


@flower("cornflower")
def _(p):
    stalk(p, 8.2, 6, seed=3)
    petals(p, 8.2, 5.4, 9, 3.7, 0.72, "2743a8", "6f95f2", 0.2, 0.9)
    petals(p, 8.2, 5.2, 6, 1.6, 0.4, "4a2f8f", "8d6fd8", 0.5)


@flower("allium")
def _(p):
    stalk(p, 8, 6.5, leaves_=3, seed=4)
    r = np.random.default_rng(4)
    p.oval(8, 5, 3.7, 3.7, "7c4aa0", height=0.6)
    for i in range(46):
        a, d = r.random() * 6.28, r.random() ** 0.5 * 3.7
        p.oval(8 + np.cos(a) * d, 5 + np.sin(a) * d, 0.5, 0.5, ("b77fd6", "d3a4ea", "9a5fc0")[i % 3], height=1.4, skin=0.5, light=0.1)


@flower("bluet")
def _(p):
    for x, y, x0 in ((4.2, 9.5, 6.5), (11.6, 8.6, 9.2), (7.8, 6.0, 8)):
        stalk(p, x, y, x0=x0, leaves_=1, seed=int(x))
        petals(p, x, y - 0.4, 4, 2.3, 1.0, "a9c1ee", "eef4ff", 0.78)
        p.oval(x, y - 0.4, 0.55, 0.55, "f0c93c", height=1.0)


@flower("daisy")
def _(p):
    for x, y, x0 in ((4.6, 8.8, 6.8), (11, 6.2, 8.8)):
        stalk(p, x, y, x0=x0, leaves_=2, seed=int(x))
        petals(p, x, y - 0.3, 11, 3.0, 0.58, "d9dde0", "ffffff", 0.1, 0.92)
        p.oval(x, y - 0.3, 1.05, 0.95, "eab021", height=1.1)


for _n, _c in {"red_tulip": ("8e1420", "c8242c", "ef5f50"), "orange_tulip": ("b14a10", "e5761c", "ffb04e"), "white_tulip": ("b9bfae", "e3e6da", "ffffff"), "pink_tulip": ("b85580", "e487aa", "ffd0e0")}.items():
    def _make(p, c=_c, n=_n):
        stalk(p, 8, 7.5, leaves_=0, seed=seed_of(n))
        for side in (-1, 1):
            p.curve((8, 16.4), (8 + side * 2.2, 12.6), (8 + side * 3.2, 8.4), 0.95, 0.25, "3f6b33", "86ab5c", skin=0.5, height=0.3)
        tulip(p, 8, 5.4, *c)
    flower(_n)(_make)


@flower("lily_of_the_valley")
def _(p):
    for side, l in ((-1, 9.5), (1, 8)):
        p.leaf(8, 16.4, UP + side * 0.38, l, 1.9, "2f6b2c", "79ab54", vein=0.25, skin=0.5)
    p.curve((8.2, 16), (7.6, 6), (11.5, 3), 0.3, 0.2, "5f8f3a", "8fb860", height=0.8)
    for x, y in ((8.1, 9.6), (8.6, 7.2), (9.6, 5.4), (11.0, 4.4), (7.0, 8.0)):
        bell(p, x, y + 0.6, 0.72, 1.3, "f4f6f0", "ffffff")


@flower("blue_orchid")
def _(p):
    for side in (-1, 1):
        p.leaf(8, 16.4, UP + side * 0.7, 6.5, 0.95, "2c6640", "74ad62", vein=0.2, skin=0.5)
    p.curve((8, 16), (6.5, 9), (9.5, 3.4), 0.3, 0.22, "4d7a38", "7fa356")
    for x, y in ((7.3, 9.0), (9.6, 6.6), (7.6, 5.4), (10.0, 3.2)):
        petals(p, x, y, 5, 2.1, 0.78, "1f7fc0", "8fdcff", 0.4)
        p.oval(x, y + 0.2, 0.42, 0.42, "f4f0d8", height=1.2)


@flower("lavender")
def _(p):
    r = np.random.default_rng(12)
    for x, top in ((3.4, 5.4), (6.0, 2.8), (8.4, 1.6), (10.6, 3.4), (13.0, 5.6)):
        x0 = 8 + (x - 8) * 0.4
        p.curve((x0, 16.4), (x0, 10), (x, top + 3), 0.26, 0.22, "56704a", "8aa074")
        for k in range(8):
            p.oval(x + (k % 2 - 0.5) * 0.9, top + k * 0.72, 0.55, 0.45, ("7d62b8", "9b83d6", "6750a4")[k % 3], height=0.7, skin=0.5)


@flower("edelweiss")
def _(p):
    for x, y, x0 in ((5, 9.6, 7), (10.8, 7.4, 8.8)):
        stalk(p, x, y, x0=x0, leaves_=2, seed=int(x), tones=("5c6b4c", "8a9a78", "bfcaae"))
        petals(p, x, y - 0.4, 8, 3.1, 0.7, "b9c2b2", "f6f8f0", 0.2, 0.9)
        for dx, dy in ((-0.6, 0), (0.6, 0.1), (0, -0.6)):
            p.oval(x + dx, y - 0.4 + dy, 0.5, 0.5, "d6b94c", height=1.2)


@flower("gentian")
def _(p):
    for x, y, x0 in ((4.4, 10.2, 6.6), (11.8, 9.6, 9.2), (8, 6.8, 8)):
        stalk(p, x, y, x0=x0, leaves_=2, seed=int(x))
        p.poly([(x - 0.8, y - 2.2), (x + 0.8, y - 2.2), (x + 0.5, y + 1.4), (x - 0.5, y + 1.4)], "1f2f9a", light=0.2, height=0.7, skin=0.5)
        petals(p, x, y - 2.4, 5, 2.3, 0.85, "2437b4", "5b7cf0", 0.3, 0.75)
        p.oval(x, y - 2.4, 0.4, 0.35, "e8ecff", height=1.2)


@flower("crocus")
def _(p):
    for a in (-0.5, -0.2, 0.2, 0.55):
        p.curve((8, 16.4), (8 + a * 4, 12), (8 + a * 9, 9.4), 0.32, 0.15, "3b6a34", "7ba65a", skin=0.4)
    for x, y, m in ((5.2, 9.8, ("6a3fa6", "8f66cc", "cdb2f0")), (10.6, 8.8, ("b98a18", "ecb93a", "ffe890"))):
        p.line([(8 + (x - 8) * 0.3, 16.4), (x, y + 2)], 0.32, 0.4, "d9dccb", "e8e4f0")
        for dx, a, c in ((-1, -0.42, m[0]), (1, 0.42, m[0]), (0, 0, m[1])):
            p.leaf(x + dx * 0.3, y + 2.4, UP + a, 4.4, 1.05, c, m[2], skin=0.6, height=0.8 + 0.2 * (dx == 0))
        p.line([(x, y + 0.2), (x, y - 1.4)], 0.22, 0.2, "f28a1e", height=1.5)


def tall(name, draw):
    """plants two blocks high: drawn once, cut in half; y runs from 0 (top) to 32"""
    def make(n):
        p = Paint(seed_of(name))
        if n.endswith("top"):
            p.y = Y * T
        else:
            p.y = Y * T + T
        draw(p)
        return p.material()
    TEXTURES[name + "_bottom"] = TEXTURES[name + "_top"] = make


def _sunflower(p):
    p.curve((8, 32.4), (7.4, 18), (8.4, 7), 0.62, 0.45, "4d6b2a", "7d9a44", skin=0.3)
    for y, side in ((27, -1), (24, 1), (20, -1), (17, 1), (14, -1)):
        p.leaf(8, y, UP + side * 1.05, 6.4, 1.7, "37602a", "7fa650", vein=0.25, skin=0.5, height=0.3)
    petals(p, 8.4, 6.4, 17, 6.0, 0.95, "d98e10", "ffd83c", 0.05)
    petals(p, 8.4, 6.4, 13, 4.9, 0.9, "eaa51a", "ffe55c", 0.25)
    p.oval(8.4, 6.4, 2.9, 2.9, "4a2f18", height=1.4)
    r = np.random.default_rng(3)
    for i in range(50):
        d, a = 2.7 * np.sqrt(i / 50), i * 2.39996
        p.oval(8.4 + d * np.cos(a), 6.4 + d * np.sin(a), 0.24, 0.24, "8b5e2c" if d > 1.4 else "2d1d10", height=1.9, light=0)


def _shrub(p, seed, tones, spots, spot, n=120, size=7.2, top=2.0):
    r = np.random.default_rng(seed)
    for a in (-0.35, 0, 0.35):
        p.line([(8, 32.4), (8 + a * 9, 16)], 0.5, 0.3, "5a4528", "7a6540")
    for i in range(n):
        a, d = r.random() * 6.28, r.random() ** 0.55
        cy = (32 + top) / 2
        x, y = 8 + np.cos(a) * d * size, cy + np.sin(a) * d * (32 - top) / 2
        t = i / n
        p.leaf(x, min(y, 31.8), r.random() * 6.28, 2.8, 0.95, mix(rgb(tones[0]), rgb(tones[1]), t), mix(rgb(tones[1]), rgb(tones[2]), t), vein=0.12, height=t, gloss=0.35, skin=0.5)
    for i in range(spots):
        a, d = i * 2.39996, np.sqrt((i + 0.5) / spots)
        spot(p, 8 + np.cos(a) * d * size * 0.82, (32 + top) / 2 - 1.5 + np.sin(a) * d * (30 - top) / 2 * 0.9, r)


def _rose(p, x, y, r):
    p.oval(x, y, 1.9, 1.8, "7e0f1e", height=1.6, skin=0.4)
    petals(p, x, y, 5, 1.9, 1.0, "9c1626", "d93a48", r.random() * 6, 0.95)
    p.oval(x, y, 0.8, 0.75, "b01c2e", height=2.0, skin=0.4)


def _cluster(cols, size=0.55, n=13, w=1.6, h=2.6):
    def draw(p, x, y, r):
        for i in range(n):
            v = i / n
            p.oval(x + (r.random() - 0.5) * 2 * w * (0.35 + 0.65 * v), y - h / 2 + h * v, size, size, cols[r.integers(len(cols))], height=1.6 + 0.02 * i, skin=0.5, light=0.15)
    return draw


def _peony(p, x, y, r):
    for d, n, c0, c1 in ((2.5, 8, "c25f86", "f3a8c2"), (1.7, 6, "d87a9c", "ffc7d8"), (0.9, 4, "eaa0b8", "ffe6ee")):
        petals(p, x, y, n, d, 0.95, c0, c1, r.random() * 6, 0.9)


tall("sunflower", _sunflower)
tall("rose_bush", lambda p: _shrub(p, 21, ("1d3f1c", "3a6c2f", "74a34c"), 11, _rose))
tall("lilac", lambda p: _shrub(p, 22, ("2a4f24", "4b7d38", "86b45a"), 11, _cluster(("a779c4", "c79fdf", "8a5cae", "dcbcf0"))))
tall("peony", lambda p: _shrub(p, 23, ("254a22", "467536", "7fab54"), 8, _peony))


# --- mushrooms --------------------------------------------------------------------------------------------------------
def shroom(p, x, base, h, w, cap, lit, stem="e6dcc4", dots=None, glow=0.0, flat=0.75):
    p.curve((x - 0.3, base), (x - 0.5, base - h * 0.5), (x, base - h), 0.75, 0.6, stem, "f6efdc", skin=0.4, height=0.2)
    y = base - h
    dx, dy = (p.x - x) / w, (p.y - y) / (w * flat)
    d = np.hypot(dx, dy)
    inside = np.clip((1 - d) * w * K / 1.6 + 0.5, 0, 1) * smooth(0.45, 0.2, dy)
    t = 0.60 - 0.45 * dx - 0.35 * dy
    p.put(inside, mix(rgb(cap), rgb(lit), np.clip(t, 0, 1)), 1.4 * np.sqrt(np.clip(1 - d * d, 0, 1)) + 0.6, gloss=0.42, skin=0.5, glow=glow)
    if dots:
        for ox, oy, s in ((-0.45, -0.25, 0.55), (0.15, -0.62, 0.5), (0.52, -0.12, 0.5), (0.02, 0.0, 0.42)):
            p.oval(x + ox * w, y + oy * w * flat, s, s * 0.85, dots, height=2.0, glow=glow, light=0.1)


@texture("red_mushroom")
def red_mushroom(name):
    p = Paint(31)
    shroom(p, 11.8, 16.4, 4.6, 2.4, "8f1512", "d8402a", dots="f6ecd8")
    shroom(p, 6.6, 16.4, 8.0, 4.3, "981712", "e04a30", dots="fbf3e2")
    return p.material()


@texture("brown_mushroom")
def brown_mushroom(name):
    p = Paint(32)
    shroom(p, 4.4, 16.4, 4.4, 2.6, "5b3d26", "a07850", flat=0.6)
    shroom(p, 9.8, 16.4, 7.0, 4.5, "644228", "b08a60", flat=0.6)
    return p.material()


@texture("glowcap")
def glowcap(name):
    p = Paint(33)
    for x, h, w in ((4.0, 5.6, 2.1), (12.2, 4.4, 1.9), (8.2, 9.4, 3.2)):
        shroom(p, x, 16.4, h, w, "137f7c", "5feadb", stem="8fd6c8", dots="d8fff4", glow=0.75, flat=1.0)
    return p.material()


def cap_block(name, tones, spot, glow=0.0):
    s = seed_of(name)
    n = fbm(4, octaves=4, seed=s)
    c = cells(3, seed=s + 1, jitter=0.9)
    m = smooth(0.36, 0.26, c.d1 + 0.06 * noise(8, seed=s + 2)) * (c.value(s + 3) > 0.25)
    color = mix(ramp(0.5 + 0.42 * n + 0.05 * grain(s), *tones), rgb(spot), m * 0.9)
    return Material(color, 0.3 * n + 0.5 * m, 0.42, skin=0.35, glow=glow * (0.35 + 0.65 * m))


define("red_mushroom_block", lambda: cap_block("red_mushroom_block", ("7c110f", "a81e18", "cc3a28", "e0583c"), "f4ead6"))
define("brown_mushroom_block", lambda: cap_block("brown_mushroom_block", ("5a3c25", "7b5638", "9a7350", "b48f68"), "c9a982"))
define("glowcap_block", lambda: cap_block("glowcap_block", ("0c5d60", "128884", "2fb8ac", "74e6d4"), "d2fff2", 0.8))


@texture("mushroom_stem", "mushroom_stem_top")
def mushroom_stem(name):
    s = seed_of(name)
    if name.endswith("top"):
        c = cells(7, seed=s)
        return Material(ramp(0.6 + 0.4 * (c.value(s + 1) - 0.5) - 0.25 * smooth(0.15, 0, c.edge), "a89a7e", "cbbfa4", "e6dcc6", "f5eedd"), 0.5 * smooth(0, 0.3, c.edge), 0.2, skin=0.35)
    n = 0.7 * noise(9, 2, seed=s) + 0.4 * noise(18, 3, seed=s + 1)
    return Material(ramp(0.6 + 0.45 * n, "a3967c", "c8bca2", "e3d9c4", "f3ecdc"), 0.7 * n, 0.2, skin=0.35)


# --- under water ------------------------------------------------------------------------------------------------------
@texture("kelp", "kelp_top")
def kelp(name):
    p, top = Paint(41), name.endswith("top")
    end = 3.0 if top else -1.0
    ys = np.linspace(16.8, end, 9)
    p.line([(8 + 1.2 * np.sin(y * np.pi / 8), y) for y in ys], 0.55, 0.3 if top else 0.55, "4b5a1c", "6f7f2c", skin=0.4)
    for i, y in enumerate(np.arange(15.5, end + 0.5, -2.6)):
        x = 8 + 1.2 * np.sin(y * np.pi / 8)
        side = 1 if i % 2 else -1
        p.leaf(x, y, UP + side * 0.95, 6.6 if not top or y > 7 else 4.4, 1.15, "5c6d22", "a9b54a", vein=0.15, skin=0.7, gloss=0.55, height=0.4)
        p.oval(x + side * 0.7, y - 0.4, 0.55, 0.65, "b5b25a", height=0.8, gloss=0.6)
    return p.material()


@texture("seagrass")
def seagrass(name):
    return blades(Paint(42), rnd(name), 20, 14.0, ("1f4d2c", "347243", "5a9c58", "95c878"), 5.8, 3.2, 0.75).material()


CORALS = {"tube": ("1e3aa8", "3a62d8", "86a8ff"), "brain": ("a83a78", "d8629e", "ffb0d2"), "bubble": ("7a2aa0", "ab4ed0", "e2a4f8"), "fire": ("9c1622", "d42e34", "ff8a70"), "horn": ("b08a14", "dcb82c", "fff08c")}


def coral_block(kind):
    s, (a, b, c) = seed_of(kind + "coral"), CORALS[kind]
    if kind == "brain":
        v = np.sin(9 * fbm(2, octaves=3, seed=s) + 3 * noise(3, seed=s + 1))
        return Material(ramp(0.5 + 0.45 * v, a, b, c), 0.9 * v, 0.4, skin=0.4)
    if kind == "tube":
        q = cells(5, seed=s, jitter=0.7)
        ring = smooth(0.42, 0.30, np.abs(q.d1 - 0.28) * 2.2)
        hole = smooth(0.20, 0.10, q.d1)
        return Material(mix(ramp(0.25 + 0.65 * ring, a, b, c), rgb(a) * 0.35, hole), 1.0 * ring - 0.6 * hole, 0.4, skin=0.4)
    if kind == "bubble":
        q = cells(5, seed=s, jitter=0.9)
        dome = np.sqrt(np.clip(1 - (q.d1 / 0.62) ** 2, 0, 1))
        return Material(ramp(0.15 + 0.62 * dome - 0.25 * (q.dx + q.dy), a, b, c), 1.4 * dome, 0.65, skin=0.55)
    if kind == "fire":
        n = ridged(4, 4, 3, seed=s)
        return Material(ramp((n - 0.55) * 2.2, a, b, c), 1.4 * n, 0.35, skin=0.4)
    q = cells(6, 5, seed=s, jitter=0.9)
    t = smooth(0.0, 0.4, q.edge)
    return Material(ramp(0.2 + 0.55 * t + 0.3 * (q.value(s) - 0.5), a, b, c), 1.0 * t, 0.35, skin=0.4)


def coral(kind):
    p, r = Paint(seed_of(kind + "fan")), np.random.default_rng(seed_of(kind + "fan"))
    a, b, c = CORALS[kind]
    if kind == "tube":
        for x, y in ((3, 7), (6, 3.4), (9.2, 1.8), (12.4, 5.2), (14, 9)):
            p.line([(8 + (x - 8) * 0.35, 16.4), (x, y)], 0.7, 1.0, a, b, skin=0.6)
            p.oval(x, y, 1.15, 0.7, c, height=0.8, skin=0.6)
            p.oval(x, y, 0.55, 0.3, a, height=0.9)
    elif kind in ("brain", "bubble"):
        for x, y, w in ((5, 11.5, 3.6), (11.2, 11, 3.8), (8, 6.6, 4.4)):
            p.oval(x, y, w, w * 0.9, b, light=0.4, skin=0.5)
            for i in range(16):
                q, d = i * 2.4, w * 0.85 * np.sqrt(i / 16)
                p.oval(x + d * np.cos(q), y + d * np.sin(q) * 0.9, 0.62, 0.62, c if i % 2 else a, height=0.8, skin=0.6, gloss=0.5)
        p.line([(8, 16.4), (8, 11)], 1.4, 1.0, a)
    else:
        def branch(x, y, ang, l, w, k):
            x1, y1 = x + np.cos(ang) * l, y + np.sin(ang) * l
            p.line([(x, y), (x1, y1)], w, w * 0.8, a if k > 2 else b, b if k > 1 else c, skin=0.6, height=0.1 * (4 - k))
            if k:
                for da in (-0.5, 0.45):
                    branch(x1, y1, ang + da * (0.8 + 0.5 * r.random()), l * 0.78, w * 0.76, k - 1)
        for q in (-0.5, 0, 0.5):
            branch(8, 16.4, UP + q, 4.6, 0.9, 3)
    return p.material()


for _c in CORALS:
    define(_c + "_coral_block", lambda c=_c: coral_block(c))
    define(_c + "_coral", lambda c=_c: coral(c))


# --- fruit and crops --------------------------------------------------------------------------------------------------
def gourd_side(seed, tones, ribs, stripes=0.0):
    u = (X * ribs) % 1
    rib = np.sin(np.pi * u) ** 0.6
    n = fbm(4, 3, octaves=3, seed=seed)
    if stripes:
        z = noise(3, 9, seed=seed + 1)
        t = 0.36 + 0.34 * n + stripes * smooth(0.30, 0.55, u + 0.12 * z) * smooth(0.95, 0.72, u + 0.12 * z)
    else:
        t = 0.10 + 0.62 * rib + 0.22 * n
    t = t - 0.22 * np.abs(Y - 0.5) * 2 * smooth(0.3, 0.5, np.abs(Y - 0.5))
    return ramp(t, *tones), 1.2 * rib


def gourd_top(seed, tones, ribs, stem):
    dx, dy = X * T - 8, Y * T - 8
    a, d = np.arctan2(dy, dx), np.hypot(dx, dy)
    rib = np.abs(np.cos(a * ribs / 2)) ** 0.6 * smooth(0.8, 4, d)
    t = 0.24 + 0.48 * rib + 0.2 * fbm(4, octaves=3, seed=seed) - 0.12 * smooth(3, 0, d)
    c, h = ramp(t, *tones), 1.1 * rib - 0.06 * d
    m = smooth(1.9, 1.4, d)
    return mix(c, ramp(0.6 + 0.4 * noise(8, seed=seed), *stem), m), h + 1.4 * m


PUMPKIN = ("8a3f0c", "c4661a", "e88a2c", "f7ad4e")
MELON = ("24481a", "3f7329", "7aa744", "c2d97a")
define("pumpkin_side", lambda: Material(*gourd_side(seed_of("pumpkin"), PUMPKIN, 4), 0.42, skin=0.15))
define("pumpkin_top", lambda: Material(*gourd_top(seed_of("pumpkin"), PUMPKIN, 16, ("4b4a22", "7a7436", "a39c58")), 0.42, skin=0.15))
define("melon_side", lambda: Material(*gourd_side(seed_of("melon"), MELON, 4, 0.55), 0.5, skin=0.15))
define("melon_top", lambda: Material(*gourd_top(seed_of("melon"), MELON, 16, ("5b5a2a", "8a8640", "b5ae68")), 0.5, skin=0.15))


@texture("jack_o_lantern")
def jack(name):
    c, h = gourd_side(seed_of("pumpkin"), PUMPKIN, 4)
    x, y = X * T, Y * T
    face = np.zeros((S, S))
    for cx in (4.6, 11.4):   # slanted eyes, a nose, a grin with teeth
        face = np.maximum(face, smooth(0.15, -0.15, np.abs(x - cx) - (y - 3.2) * 0.75) * smooth(3.0, 3.4, y) * smooth(6.6, 6.2, y))
    face = np.maximum(face, smooth(0.15, -0.15, np.abs(x - 8) - (y - 6.8) * 0.6) * smooth(6.6, 7.0, y) * smooth(8.8, 8.4, y))
    curve = 10.4 + 0.045 * (x - 8) ** 2 * -1 + 1.0
    mouth = smooth(0.2, -0.2, np.abs(y - curve - 0.4) - 1.25) * smooth(6.0, 5.6, np.abs(x - 8))
    tooth = (smooth(0.75, 0.55, np.abs((x - 5.4 + 8) % 5.2 - 2.6 + 0.0)) * (y < curve + 0.3)) + smooth(0.7, 0.5, np.abs(x - 8)) * (y > curve + 0.6)
    face = np.maximum(face, mouth * (1 - np.clip(tooth, 0, 1)))
    rim = np.clip(blur(face, 5) * 2.2, 0, 1) * (1 - face)      # the cut edge is dark and wet
    fire = ramp(0.55 + 0.45 * smooth(4, 13, y) + 0.12 * noise(5, seed=3), "ffb02e", "ffd860", "fff7c8")
    c = mix(c * rgb("d9c8b4"), rgb("5e2606"), rim * 0.95)
    return Material(mix(c, fire, face), h * (1 - face) - 0.8 * face, 0.4, glow=face * 0.95, shade=0.2)


def crop(name):
    kind, _, stage = name.rpartition("_")
    k = int(stage)
    p, r = Paint(seed_of(kind)), rnd(kind)
    if kind == "wheat":
        h = (4.0, 8.0, 12.0, 14.0)[k]
        ripe = k == 3
        tones = ("4d7a2a", "7ba53e", "a9c95e") if not ripe else ("a07a2c", "cfa648", "efd27a")
        for i in range(11):
            x = 1.2 + i * 1.36 + (r.random() - 0.5) * 0.7
            hh, dx = h * (0.82 + 0.18 * r.random()), (r.random() - 0.5) * 1.8
            p.curve((x, 16.6), (x, 16 - hh * 0.6), (x + dx, 16.4 - hh), 0.32, 0.22, tones[0], tones[1], skin=0.4, height=0.05 * i)
            if k < 3 or i % 3 == 0:
                p.leaf(x, 16 - hh * 0.35, UP + (0.6 if i % 2 else -0.6), hh * 0.42, 0.42, tones[0], tones[2], skin=0.5)
            if k >= 2:
                for q in range(5):
                    y = 16.4 - hh + q * 0.82
                    p.oval(x + dx + (0.36 if q % 2 else -0.36), y, 0.45, 0.55, tones[2] if q % 2 else tones[1], height=0.9, light=0.15)
                p.line([(x + dx, 16.4 - hh), (x + dx * 1.2, 14.8 - hh)], 0.13, 0.08, tones[2])
    else:
        carrot = kind == "carrots"
        h = (3.4, 6.0, 8.6, 10.6)[k]
        for q, x in enumerate((3.0, 8.0, 13.0)):
            for i in range(5 + k):
                a = UP + (r.random() - 0.5) * 1.7
                l = h * (0.6 + 0.4 * r.random())
                if carrot:
                    ex, ey = x + np.cos(a) * l * 0.55, 16.2 + np.sin(a) * l
                    p.curve((x, 16.4), (x, 16 - l * 0.5), (ex, ey), 0.24, 0.16, "3c6b28", "78a944", skin=0.5)
                    for t in (0.45, 0.65, 0.85, 1.0):
                        for side in (-1, 1):
                            p.leaf(x + (ex - x) * t, 16.4 + (ey - 16.4) * t, a + side * 0.9, 1.5, 0.35, "4a7d30", "93c45a", skin=0.5, height=0.3)
                else:
                    p.leaf(x, 16.2, a, l, 1.0, "2f5a26", "79a64a", vein=0.25, skin=0.5, height=0.05 * i)
            if k == 3:
                if carrot:
                    p.oval(x, 15.7, 1.15, 0.9, "ec7a1c", light=0.3, height=1.2, gloss=0.4)
                else:
                    p.oval(x + 0.6, 15.6, 1.4, 0.95, "c79f60", light=0.3, height=1.2)
                    p.oval(x + 1.2, 16.0 - h * 0.75, 0.6, 0.6, "efe6f4", height=1.0)
    return p.material()


for _k in ("wheat", "carrots", "potatoes"):
    for _i in range(4):
        TEXTURES[f"{_k}_{_i}"] = crop
