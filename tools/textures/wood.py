"""Trees: bark, timber, planks, doors, leaves."""
import numpy as np

from core import *

# bark tones dark to light, timber tones, kind of bark, kind of leaf, leaf tones (greyish where the biome gives the colour)
WOODS = {
    "oak": (("33271b", "54422e", "776144", "97805c"), ("7f6038", "a07b48", "bd9860", "d2b07a"), "furrow", "lobed", ("3f4638", "6c755f", "a0aa8c", "d2dbba")),
    "birch": (("8f8a80", "cfcabf", "ebe7de", "faf8f2"), ("b39a6c", "cdb588", "e0cca2", "efdfbd"), "birch", "small", ("4a5040", "7f8769", "b0b98f", "dfe6bf")),
    "spruce": (("261c15", "3f3026", "5a4638", "75604e"), ("553c24", "71512f", "8a673f", "a07d53"), "scale", "needle", ("303a34", "55645a", "7f9181", "adbfa9")),
    "redwood": (("3b231a", "5e3829", "7f4f3c", "9e6f58"), ("6d3421", "8f4a2f", "a9603f", "c07a56"), "fibre", "needle", ("323c30", "5a6a52", "889a79", "b9caa2")),
    "mahogany": (("33251d", "52402f", "705a42", "8c7558"), ("4f2116", "6f3020", "8a442e", "a25b41"), "smooth", "broad", ("2f3a26", "57653f", "869463", "bfcc93")),
    "acacia": (("3f3a33", "5f584e", "807769", "9e9484"), ("8a4220", "ab582b", "c5703e", "d98d59"), "scale", "small", ("484a34", "7a7d58", "a9ac7c", "d6d9a8")),
    "maple": (("47403a", "675e55", "877c70", "a69a8b"), ("a37b4d", "bf9766", "d6b385", "e8cba4"), "furrow", "star", ("7a1f12", "b8401a", "de7426", "f4b04a")),
    "cherry": (("35201f", "52332f", "704a43", "91665c"), ("9e5c4d", "bb7767", "d29686", "e6b6a8"), "ring", "blossom", ("b05a7e", "dc8bab", "f3b8cd", "ffe6ee")),
    "willow": (("3b3525", "5a5136", "7a6f4c", "998e67"), ("7b7347", "978e5d", "b0a878", "c7c197"), "furrow", "long", ("454d33", "78825a", "a7b17f", "d7dfae")),
    "palm": (("5d472c", "7e6442", "a0845b", "bfa379"), ("9d7940", "ba9555", "d2b073", "e5ca96"), "palm", "frond", ("3f4a2c", "71804b", "a4b274", "dbe5a9")),
    "driftwood": (("615c54", "807a71", "a09a90", "bdb8ae"), ("8a837a", "a39c92", "bab4a9", "cfcac0"), "fibre", None, None),
}


def furrows(n, seed, wobble=0.045, gaps=0.35):
    """deep cracks running up the trunk, 0..1; they wander, fade out and start again"""
    r = np.random.default_rng(seed)
    out = np.zeros((S, S))
    for i in range(n):
        x0 = (i + 0.25 + 0.5 * r.random()) / n + wobble * noise(1, 2, seed=seed + 11 * i, x=np.zeros_like(X)) + 0.4 * wobble * noise(1, 5, seed=seed + 11 * i + 1, x=np.zeros_like(X))
        d = np.abs((X - x0 + 0.5) % 1 - 0.5) * T
        depth = smooth(-gaps - 0.35, -gaps + 0.25, noise(1, 3, seed=seed + 11 * i + 2, x=np.zeros_like(X)))
        out = np.maximum(out, smooth(1.0 + 0.5 * r.random(), 0.15, d) * depth)
    return out


def bark(kind, tones, seed):
    """-> colour, height; the grain runs up and down"""
    if kind == "furrow":
        f = furrows(5, seed)
        wx = X + 0.03 * noise(2, 3, seed=seed + 60)
        ribs = 0.6 * noise(9, 2, seed=seed + 61, x=wx % 1) + 0.5 * noise(13, 5, seed=seed + 62, x=wx % 1)
        breaks = smooth(0.12, 0.0, np.abs(noise(4, 5, seed=seed + 63)))
        n = fbm(5, 4, octaves=3, seed=seed + 64)
        t = 0.60 + 0.34 * ribs + 0.20 * n - 0.55 * f - 0.18 * breaks + 0.05 * grain(seed)
        return ramp(t, *tones), 0.55 * ribs - 1.25 * f - 0.35 * breaks + 0.15 * n
    if kind == "scale":
        c = cells(5, 3, seed=seed, jitter=0.8, x=(X + 0.03 * noise(4, seed=seed + 1)) % 1)
        plate = smooth(0.02, 0.34, c.edge)
        n = fbm(5, 7, octaves=3, seed=seed + 2)
        flake = 0.5 + 0.5 * np.sin(c.dy * 9 + 5 * c.value(seed + 3))
        t = 0.06 + 0.56 * plate + 0.24 * (c.value(seed + 4) - 0.35) + 0.2 * n + 0.10 * flake * plate
        return ramp(t, *tones), 1.1 * plate + 0.25 * flake + 0.2 * n
    if kind == "fibre":
        f = furrows(3, seed, 0.05)
        wx = X + 0.03 * noise(2, 3, seed=seed + 60)
        n = 0.6 * noise(8, 2, seed=seed + 61, x=wx % 1) + 0.4 * noise(16, 3, seed=seed + 62, x=wx % 1) + 0.25 * noise(24, 5, seed=seed + 63)
        t = 0.55 + 0.46 * n - 0.50 * f + 0.05 * grain(seed)
        return ramp(t, *tones), 0.8 * n - 1.2 * f
    if kind == "birch":
        n = fbm(3, 6, octaves=3, seed=seed)
        c = cells(3, 6, seed=seed + 1, jitter=1.0)
        thin = smooth(0.16, 0.02, np.abs(c.dy)) * smooth(0.62, 0.42, np.abs(c.dx)) * (c.value(seed + 2) > 0.46)
        eye = cells(2, 2, seed=seed + 3, jitter=0.9)
        knot = smooth(0.30, 0.20, np.hypot(eye.dx * 0.75, eye.dy * 1.5)) * (eye.value(seed + 4) > 0.62)
        t = 0.66 + 0.34 * n - 0.12 * smooth(0.3, 0.7, noise(2, 9, seed=seed + 5))
        color = mix(ramp(t, *tones), rgb("48423c"), np.clip(thin * 0.72 + knot * 0.85, 0, 1))
        return color, 0.25 * n - 0.35 * thin - 0.3 * knot
    if kind == "ring":
        wy = Y + 0.012 * noise(3, 3, seed=seed)
        bands = noise(1, 6, seed=seed + 1, y=wy % 1)
        c = cells(3, 7, seed=seed + 2, jitter=1.0)
        lens = smooth(0.17, 0.05, np.abs(c.dy)) * smooth(0.55, 0.35, np.abs(c.dx)) * (c.value(seed + 3) > 0.45)
        n = fbm(4, 5, octaves=3, seed=seed + 4)
        return mix(ramp(0.48 + 0.36 * bands + 0.24 * n, *tones), rgb("c79a86"), lens * 0.6), 0.4 * bands + 0.45 * lens + 0.15 * n
    if kind == "palm":
        wy = Y + 0.025 * np.sin(X * 2 * np.pi * 2) + 0.012 * noise(4, 4, seed=seed)
        r = (wy * 4) % 1
        lip = smooth(0.0, 0.16, r)
        n = fbm(12, 4, octaves=3, seed=seed + 1)
        return ramp(0.16 + 0.70 * (1 - r) * lip + 0.26 * n + 0.18 * lip, *tones), 1.2 * lip * (1 - 0.7 * r) + 0.25 * n
    wx = X + 0.02 * noise(2, 3, seed=seed + 60)              # smooth: long fine streaks and a few scars
    n = 0.55 * noise(6, 2, seed=seed, x=wx % 1) + 0.40 * noise(13, 3, seed=seed + 1, x=wx % 1) + 0.30 * noise(7, 9, seed=seed + 5)
    c = cells(3, 5, seed=seed + 2, jitter=1.0)
    scar = smooth(0.13, 0.03, np.abs(c.dy)) * smooth(0.50, 0.30, np.abs(c.dx)) * (c.value(seed + 3) > 0.55)
    crack = 0.7 * furrows(3, seed + 3, 0.04, 0.1)
    return ramp(0.52 + 0.40 * n - 0.36 * crack - 0.26 * scar + 0.05 * grain(seed), *tones), 0.5 * n - 0.4 * scar - 0.7 * crack


def timber(tones, seed, fx=2, fy=9, wobble=0.05, knots=0):
    """long grain running left to right -> tone 0..1, height"""
    wy = Y + wobble * noise(2, 2, seed=seed)
    k = np.zeros((S, S))
    if knots:
        r = np.random.default_rng(seed + 9)
        for _ in range(knots):
            cx, cy = r.random(2)
            dx, dy = (X - cx + 0.5) % 1 - 0.5, (Y - cy + 0.5) % 1 - 0.5
            d = np.hypot(dx * 0.7, dy * 1.4)
            wy = wy + 0.05 * np.exp(-(d / 0.09) ** 2) * np.sign(dy)
            k = np.maximum(k, smooth(0.055, 0.03, d))
    n = 0.55 * noise(fx, fy, seed=seed + 1, y=wy % 1) + 0.30 * noise(fx * 2, fy * 2, seed=seed + 2, y=wy % 1) + 0.25 * noise(fx + 1, 30, seed=seed + 3, y=wy % 1)
    return np.clip(0.54 + 0.42 * n - 0.55 * k, 0, 1), 0.35 * n - 0.3 * k


def log_side(name):
    tones, _, kind, _, _ = WOODS[name.replace("_log", "")]
    color, h = bark(kind, tones, seed_of(name))
    return Material(color, h, 0.13 if kind != "birch" else 0.22, porous=0.35, depth=1.1)


def rings(name, stripped):
    wood = name.replace("stripped_", "").replace("_log_top", "")
    tones, inner, kind, _, _ = WOODS[wood]
    s = seed_of(name)
    cx, cy = X * T - 8 + 0.4 * noise(2, seed=s), Y * T - 8 + 0.4 * noise(2, seed=s + 1)
    sq, ro = np.maximum(np.abs(X * T - 8), np.abs(Y * T - 8)), np.hypot(cx, cy)
    d = np.hypot(cx - 0.6, cy + 0.4) + 0.12 * np.maximum(np.abs(cx), np.abs(cy)) + 0.9 * noise(2, seed=s + 9) + 0.4 * noise(4, seed=s + 10)   # grown, not turned on a lathe
    if wood == "palm":                                       # palms have fibres, not rings
        c = cells(11, seed=s, jitter=1.0)
        t, h = 0.45 + 0.4 * (c.value(s + 1) - 0.5) + 0.25 * smooth(0.25, 0.1, c.d1), 0.3 * c.value(s + 2)
    else:
        years = d * 0.50 + 0.22 * np.sin(d * 1.1 + s % 5) + 0.10 * noise(3, seed=s + 2)    # good years and poor ones
        late = smooth(0.45, 0.95, years % 1) * smooth(1.0, 0.97, years % 1)                  # the dark wood of autumn
        t = 0.40 + 0.045 * d - 0.26 * late + 0.12 * noise(9, seed=s + 3) + 0.10 * noise(5, seed=s + 4)    # the heart is darker
        h = -0.18 * late
    a = np.arctan2(cy, cx)
    split = smooth(0.09, 0.0, np.abs(np.sin(a * 0.5 + s % 7))) * smooth(0.6, 1.4, d) * smooth(6.2, 4.0, d)
    color, h = ramp(t - 0.35 * split, *inner), h - 0.6 * split
    gloss = np.full((S, S), 0.2)
    if not stripped:
        bc, bh = bark(kind, tones, s + 40)
        rim = smooth(6.35, 6.75, sq + 0.25 * noise(6, seed=s + 5))
        color, h, gloss = mix(color, bc * 0.9, rim), mix(h, 0.5 + 0.3 * bh, rim), mix(0.2, 0.12, rim)
        color = color * (1 - 0.25 * smooth(5.4, 6.3, sq) * (1 - rim))[..., None]
    else:
        color = color * (1 - 0.18 * smooth(6.6, 7.4, sq))[..., None]
    return Material(color, h, gloss, porous=0.3)


def stripped_side(name):
    wood = name.replace("stripped_", "").replace("_log", "")
    s = seed_of(name)
    t, h = timber(None, s, 2, 7, 0.06, knots=1)
    color = ramp(t + 0.04, *WOODS[wood][1])
    return Material(np.swapaxes(color, 0, 1), h.T, 0.26, porous=0.2)


def planks(name):
    wood = name.replace("_planks", "")
    s = seed_of(name)
    inner = WOODS[wood][1]
    r = np.random.default_rng(s)
    color, height, gloss = np.zeros((S, S, 3)), np.zeros((S, S)), np.zeros((S, S))
    for b in range(4):                                       # four boards, joints out of step
        t, h = timber(None, s + 17 * b, 1 + b % 2, 9, 0.03, knots=int(r.random() < 0.45))
        shade = 0.86 + 0.24 * r.random()
        joint = ((b * 7 + 3 + int(r.integers(3))) % 16)
        y0 = b * 4
        row = (Y * T >= y0) & (Y * T < y0 + 4)
        yy = Y * T - y0
        dj = np.abs((X * T - joint + 8) % 16 - 8)
        gap = np.maximum(smooth(0.55, 0.12, np.minimum(yy, 4 - yy)), smooth(0.42, 0.10, dj))
        nail = smooth(0.42, 0.2, np.hypot((X * T - joint - 1.5 + 8) % 16 - 8, yy - 2)) + smooth(0.42, 0.2, np.hypot((X * T - joint + 1.5 + 8) % 16 - 8, yy - 2))
        c = ramp(t, *inner) * shade
        c = mix(c, c * 0.36, gap)
        c = mix(c, c * 0.55, np.clip(nail, 0, 1) * 0.8)
        color = np.where(row[..., None], c, color)
        height = np.where(row, 0.6 * h - 0.9 * gap + 0.12 * (shade - 1) + 0.25 * np.clip(nail, 0, 1), height)
        gloss = np.where(row, 0.30 + 0.08 * (t - 0.5), gloss)
    return Material(color, height, gloss, porous=0.2)


# --- joinery ----------------------------------------------------------------------------------------------------------
IRON = ("2f3136", "5b5f66", "8d9299")
DOOR_STYLE = {"oak": 0, "birch": 1, "spruce": 2, "redwood": 2, "mahogany": 1, "acacia": 3, "maple": 0, "cherry": 3, "willow": 2, "palm": 3}


def board(p, wood, x0, y0, x1, y1, seed, along="y", tone=1.0, raise_=0.6):
    """a plank with softened edges"""
    t, _ = timber(None, seed, 1, 9, 0.03)
    if along == "y":
        t = t.T
    c = ramp(t, *WOODS[wood][1]) * tone
    d = np.minimum(np.minimum(p.x - x0, x1 - p.x), np.minimum(p.y - y0, y1 - p.y))
    c = c * (0.70 + 0.30 * smooth(0.0, 0.8, d))[..., None]
    lit = 1 + 0.10 * smooth(0.9, 0.2, p.y - y0) - 0.10 * smooth(0.9, 0.2, y1 - p.y)
    p.put(np.clip(d * K / 1.2 + 0.5, 0, 1), c * lit[..., None], raise_ * smooth(0, 0.7, d), gloss=0.32)


def metal_bit(p, x0, y0, x1, y1):
    d = np.minimum(np.minimum(p.x - x0, x1 - p.x), np.minimum(p.y - y0, y1 - p.y))
    n = noise(9, seed=5)
    p.put(np.clip(d * K / 1.2 + 0.5, 0, 1), ramp(0.55 + 0.4 * n + 0.3 * smooth(0.5, 0, p.y - y0), *IRON), 1.3 + 0.2 * smooth(0, 0.4, d), gloss=0.55 + 0.1 * n, metal=1.0)


def door(name):
    wood, _, half = name.rpartition("_door_")
    top, style, s = half == "top", DOOR_STYLE[wood], seed_of(wood + "_door")
    p = Paint(s)
    if style == 0:      # frame with two panels, a small window in the upper half
        board(p, wood, 0, -2, 16, 18, s, tone=0.72, raise_=0.2)
        for x0, x1 in ((0, 2.6), (13.4, 16)):
            board(p, wood, x0, -2, x1, 18, s + int(x0), tone=1.02)
        board(p, wood, 2.6, 0 if top else 13, 13.4, 2.6 if top else 16, s + 3, along="x", tone=0.98)
        if top:
            board(p, wood, 2.6, 8.6, 13.4, 11.2, s + 4, along="x", tone=0.98)
            p.erase(((p.x > 3.6) & (p.x < 12.4) & (p.y > 3.4) & (p.y < 7.8)).astype(float))
            board(p, wood, 7.4, 2.6, 8.6, 8.6, s + 5)
            board(p, wood, 3.4, 12.2, 12.6, 18, s + 6, tone=1.06, raise_=0.5)
        else:
            board(p, wood, 3.4, -2, 12.6, 1.6, s + 6, tone=1.06, raise_=0.5)
            board(p, wood, 2.6, 2.6, 13.4, 5.2, s + 7, along="x", tone=0.98)
            board(p, wood, 3.4, 6.2, 12.6, 12.2, s + 8, tone=1.06, raise_=0.5)
    elif style == 1:    # three glazed rows above, one raised panel below
        board(p, wood, 0, -2, 16, 18, s, tone=0.98)
        if top:
            for x0 in (2.4, 8.6):
                for y0 in (2.4, 8.4):
                    p.erase(((p.x > x0) & (p.x < x0 + 5) & (p.y > y0) & (p.y < y0 + 4.8)).astype(float))
        else:
            board(p, wood, 2.2, 1.6, 13.8, 13.6, s + 2, tone=0.80, raise_=0.1)
            board(p, wood, 3.4, 2.8, 12.6, 12.4, s + 3, tone=1.05, raise_=0.7)
    elif style == 2:    # rough boards held by iron straps
        for i in range(4):
            board(p, wood, i * 4, -2, i * 4 + 4, 18, s + i, tone=0.86 + 0.09 * ((i * 7 + s) % 4))
        y = 4.2 if top else 10.0
        metal_bit(p, 0, y, 13.2, y + 1.8)
        for x in (2, 6, 10):
            p.oval(x, y + 0.9, 0.62, 0.62, "b9bec6", bulge=0.8, gloss=0.6, metal=1.0, height=1.5)
    else:               # slatted
        board(p, wood, 0, -2, 16, 18, s, tone=0.60, raise_=0.0)
        for i in range(-1, 6):
            board(p, wood, 1.8, i * 3.2 + 0.3, 14.2, i * 3.2 + 2.9, s + i, along="x", tone=1.0 + 0.05 * (i % 2))
        for x0, x1 in ((0, 2.2), (13.8, 16)):
            board(p, wood, x0, -2, x1, 18, s + 9 + int(x0), tone=0.98)
    for edge in ((0, top), (15.2, False)):
        pass
    if not top:         # handle
        metal_bit(p, 12.6, 0.2, 14.6, 3.2)
        p.oval(13.6, 1.4, 0.8, 0.8, "c9a24a", bulge=1.0, gloss=0.75, metal=0.0, height=1.8, f0=0.6)
    return p.material(shade=0.4)


def trapdoor(name):
    wood = name.replace("_trapdoor", "")
    s = seed_of(name)
    p = Paint(s)
    if DOOR_STYLE[wood] in (1, 3):
        for a in (0, 1, 2, 3):
            board(p, wood, a * 4 + 0.6, 0, a * 4 + 3.4, 16, s + a, tone=0.92)
        for a in (0, 6.6, 13.2):
            board(p, wood, 0, a, 16, a + 2.8, s + 5 + int(a), along="x", tone=1.04, raise_=0.9)
    else:
        for i in range(4):
            board(p, wood, 0, i * 4, 16, i * 4 + 4, s + i, along="x", tone=0.88 + 0.08 * ((i * 5 + s) % 3))
        metal_bit(p, 2.2, 0, 3.8, 16)
        metal_bit(p, 12.2, 0, 13.8, 16)
        for y in (2, 6, 10, 14):
            for x in (3, 13):
                p.oval(x, y, 0.6, 0.6, "b9bec6", bulge=0.8, gloss=0.6, metal=1.0, height=1.5)
    return p.material(shade=0.4)


# --- leaves -----------------------------------------------------------------------------------------------------------
def canopy(kind, tones, seed, density=1.0):
    """overlapping leaves with gaps between them; those painted last lie on top and are brighter"""
    p = Paint(seed, wrap=True)
    r = np.random.default_rng(seed)
    n = {"lobed": 62, "small": 105, "needle": 74, "broad": 34, "star": 40, "blossom": 88, "long": 96, "frond": 62}[kind]
    n = int(n * density)
    # spread evenly but not regularly
    pts = []
    for i in range(n):
        best = max((r.random(2) * T for _ in range(6)), key=lambda q: min([np.hypot(*(((q - o + 8) % 16) - 8)) for o in pts[-14:]] or [9]))
        pts.append(best)
    for i, (x, y) in enumerate(pts):
        t = i / n
        tone = 0.10 + 0.62 * t + 0.28 * r.random()
        c0, c1 = ramp(np.array([[tone]]), *tones)[0, 0], ramp(np.array([[min(tone + 0.18, 1)]]), *tones)[0, 0]
        kw = dict(height=1.6 * t, gloss=0.30, skin=0.65)
        a = r.random() * 2 * np.pi
        if kind == "lobed":
            for da, l in ((0, 2.5), (0.95, 1.7), (-0.95, 1.7)):
                p.leaf(x, y, a + da, l, 0.62, c0, c1, vein=0.12, **kw)
        elif kind == "small":
            p.leaf(x, y, a, 1.9 + r.random() * 0.6, 0.72, c0, c1, vein=0.10, **kw)
        elif kind == "needle":
            a = np.pi / 2 + (r.random() - 0.5) * 2.4
            dx, dy = np.cos(a), np.sin(a)
            for k in np.linspace(0, 2.4, 4):
                for side in (-1, 1):
                    b = a + side * 0.85
                    p.line([(x + dx * k, y + dy * k), (x + dx * k + np.cos(b) * 1.15, y + dy * k + np.sin(b) * 1.15)], 0.24, 0.12, c0, c1, bulge=0.3, **kw)
        elif kind == "broad":
            p.leaf(x, y, a, 4.4 + r.random() * 1.2, 1.35, c0, c1, vein=0.25, **kw)
        elif kind == "star":
            for da, l in ((0, 2.6), (0.8, 2.2), (-0.8, 2.2), (1.7, 1.5), (-1.7, 1.5)):
                p.leaf(x, y, a + da, l, 0.42, c0, c1, vein=0.15, **kw)
        elif kind == "blossom":
            if i % 5 == 0:
                p.leaf(x, y, a, 2.0, 0.6, "6d8a3c", "a3b85c", **kw)
            else:
                for da in np.arange(5) * 2 * np.pi / 5:
                    p.oval(x + 0.62 * np.cos(a + da), y + 0.62 * np.sin(a + da), 0.55, 0.5, c1, light=0.1, bulge=0.3, **kw)
                p.oval(x, y, 0.26, 0.26, "c2487a", bulge=0.3, **{**kw, "height": 1.6 * t + 0.3})
        elif kind == "long":
            p.leaf(x, y, np.pi / 2 + (r.random() - 0.5) * 0.8, 3.6 + r.random(), 0.42, c0, c1, **kw)
        else:
            a = np.pi / 2 + (r.random() - 0.5) * 2.0
            p.leaf(x, y, a, 5.2, 0.55, c0, c1, vein=0.3, **kw)
    return p


def leaves(name):
    wood = name.replace("_leaves", "")
    _, _, _, kind, tones = WOODS[wood]
    p = canopy(kind, tones, seed_of(name))
    return p.material(tiles=True, cut=0.62, shade=0.45, crisp=0.3)


GREEN = {"oak": ("2f4a1c", "5c8230", "94b552"), "birch": ("4a6a24", "7da23a", "b4d060"), "spruce": ("1d3a2a", "38604a", "638f6e"), "redwood": ("254228", "48704a", "7ba070"),
         "mahogany": ("234a16", "48802a", "83b84a"), "acacia": ("4f5f20", "84963a", "b8c566"), "maple": ("9a2f14", "d0601e", "f0a03c"), "cherry": ("c0648c", "e896b6", "ffd0e0"),
         "willow": ("46581f", "7a9040", "aebf6c"), "palm": ("355a1e", "659438", "a0c45c")}


def sapling(name):
    wood = name.replace("_sapling", "")
    s = seed_of(name)
    p, r = Paint(s), np.random.default_rng(s)
    dark, mid, light = GREEN[wood]
    stem = WOODS[wood][0]
    kind = WOODS[wood][3]
    if kind == "needle":
        p.line([(8, 16.5), (8, 2.5)], 0.6, 0.3, stem[1], stem[2])
        for i in range(7):
            y, l = 13.2 - i * 1.7, 5.0 - i * 0.62
            for side in (-1, 1):
                p.curve((8, y - 1.0), (8 + side * l * 0.6, y - 0.6), (8 + side * l, y + 0.9), 0.62, 0.28, dark if i % 2 else mid, light, gloss=0.3, skin=0.5)
        p.line([(8, 3), (8, 1.2)], 0.4, 0.2, light)
    elif kind == "frond":
        p.line([(8, 16.5), (8, 9)], 0.9, 0.6, stem[1], stem[2])
        for dx, dy in ((-6, 2), (6, 2), (-5, -3.5), (5, -3.5), (-1.5, -7), (2, -7)):
            p.curve((8, 9), (8 + dx * 0.6, 9 + dy - 2), (8 + dx, 9 + dy + 1.5), 0.62, 0.22, mid, light, gloss=0.3, skin=0.5)
    else:
        p.curve((8, 16.5), (7.6, 11), (8.2, 5), 0.6, 0.35, stem[1], stem[2])
        for x, y in ((5.2, 9.5), (11, 8.6)):
            p.curve((8, 12), (8, 10), (x, y), 0.35, 0.25, stem[1], stem[2])
        w, l = {"broad": (1.1, 4.0), "long": (0.45, 4.2), "blossom": (0.75, 2.2), "star": (0.6, 2.6)}.get(kind, (0.85, 3.0))
        for i in range(26):
            a = r.random() * 2 * np.pi
            d = r.random() ** 0.6
            x, y = 8 + np.cos(a) * d * 4.4, 6.4 + np.sin(a) * d * 3.6
            c0, c1 = mix(rgb(dark), rgb(mid), i / 26), mix(rgb(mid), rgb(light), i / 26)
            ang = np.pi / 2 + (r.random() - 0.5) if kind == "long" else np.arctan2(y - 8, x - 8) + (r.random() - 0.5)
            p.leaf(x, y, ang, l, w, c0, c1, vein=0.12, height=i / 26, gloss=0.3, skin=0.5)
    return p.material()


for _w, (_, _, _, _leaf, _) in WOODS.items():
    TEXTURES[_w + "_log"] = log_side
    TEXTURES[_w + "_log_top"] = lambda n: rings(n, False)
    if _w == "driftwood":
        continue
    TEXTURES["stripped_" + _w + "_log"] = stripped_side
    TEXTURES["stripped_" + _w + "_log_top"] = lambda n: rings(n, True)
    TEXTURES[_w + "_planks"] = planks
    TEXTURES[_w + "_leaves"] = leaves
    TEXTURES[_w + "_sapling"] = sapling
    TEXTURES[_w + "_door_bottom"] = TEXTURES[_w + "_door_top"] = door
    TEXTURES[_w + "_trapdoor"] = trapdoor
