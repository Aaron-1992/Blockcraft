"""Stone in all its forms: twelve natural rocks, their polished and brick versions, ores and crystals."""
import numpy as np

from core import *

ROCKS = ["stone", "granite", "diorite", "andesite", "limestone", "sandstone", "red_sandstone", "slate", "marble", "basalt", "tuff", "gneiss"]


def cracks(seed, n=3, width=0.05, wobble=0.05):
    """thin branching fractures, 1 in the crack"""
    wx, wy = X + wobble * noise(5, seed=seed + 1), Y + wobble * noise(5, seed=seed + 2)
    c = cells(n, seed=seed, x=wx % 1, y=wy % 1)
    gaps = smooth(0.05, 0.35, noise(3, seed=seed + 3))
    return smooth(width, 0, c.edge) * gaps


def speckled(name, colors, weights, n, seed, relief=0.25):
    """interlocking mineral grains"""
    c = cells(n, seed=seed, jitter=1.0)
    pick = c.value(seed + 1)
    edges = np.cumsum(weights) / np.sum(weights)
    kind = np.searchsorted(edges, pick)
    cols = np.array([rgb(x) for x in colors])
    tone = 1 + 0.16 * (c.value(seed + 2) - 0.5)
    color = cols[np.minimum(kind, len(colors) - 1)] * tone[..., None]
    h = relief * (c.value(seed + 3) - 0.5) + 0.35 * fbm(4, octaves=3, seed=seed + 4) - 0.10 * smooth(0.12, 0, c.edge)
    return color, h, kind


# Each rock returns colour, height, gloss; masonry reuses them for its stones.
def stone(seed):
    n = fbm(4, octaves=5, seed=seed, gain=0.62)
    big = fbm(2, octaves=2, seed=seed + 9)
    c = cracks(seed + 20, 3, 0.07)
    chips = cells(9, seed=seed + 5)
    h = 0.75 * n + 0.18 * (chips.value(seed + 6) - 0.5) - 0.7 * c
    t = 0.5 + 0.42 * n + 0.12 * big + 0.05 * grain(seed + 7)
    color = ramp(t, "56575a", "74757a", "8b8b8d", "a19f9c")
    color = mix(color, color * rgb("fff1dd"), smooth(0.0, 0.6, big) * 0.6)
    return mix(color, rgb("3e3f43"), c * 0.75), h, 0.24 + 0.10 * n


def granite(seed):
    color, h, kind = speckled("granite", ["b07b66", "9a6554", "c9a08c", "8d8580", "433c3d"], [3.4, 2.4, 1.6, 1.6, 1.0], 11, seed)
    return color, h, np.where(kind == 4, 0.45, 0.30) + 0.05 * grain(seed + 1)


def diorite(seed):
    color, h, kind = speckled("diorite", ["dcdad5", "c4c3c0", "a9a9aa", "55575c"], [3, 2.6, 1.4, 1.5], 12, seed)
    return color, h, np.where(kind == 3, 0.42, 0.30)


def andesite(seed):
    n = fbm(5, octaves=4, seed=seed)
    c = cells(12, seed=seed + 1, jitter=1.0)
    fleck = smooth(0.80, 0.88, c.value(seed + 2)) * smooth(0.55, 0.35, c.d1)
    dark = smooth(0.86, 0.93, c.value(seed + 3)) * smooth(0.55, 0.35, c.d1)
    color = ramp(0.5 + 0.45 * n + 0.06 * grain(seed), "6d6f70", "828586", "989a98")
    color = mix(mix(color, rgb("bdbeb8"), fleck * 0.9), rgb("4c4f52"), dark * 0.8)
    return color, 0.5 * n + 0.2 * fleck, 0.26 + 0.08 * fleck


def limestone(seed):
    wy = Y + 0.025 * noise(2, 3, seed=seed)
    beds = noise(1, 7, seed=seed + 1, y=wy % 1)
    n = fbm(5, octaves=4, seed=seed + 2)
    c = cells(7, seed=seed + 3, stretch=1.7)
    shell = smooth(0.78, 0.86, c.value(seed + 4)) * smooth(0.38, 0.30, c.d1) * smooth(0.10, 0.18, c.d1)
    color = ramp(0.5 + 0.30 * n + 0.28 * beds, "a79d88", "c2b79f", "d3cab4", "e0d9c6")
    color = mix(color, rgb("eee8da"), shell * 0.8)
    return color, 0.45 * n + 0.30 * beds + 0.25 * shell, 0.18 + 0.05 * n


def sandstone(seed, tones=("b9975f", "d0b078", "dec48d", "e9d5a5")):
    wy = Y + 0.03 * noise(2, 2, seed=seed)
    beds = noise(1, 8, seed=seed + 1, y=wy % 1) + 0.5 * noise(2, 16, seed=seed + 2, y=wy % 1)
    n = fbm(8, octaves=3, seed=seed + 3)
    pits = smooth(0.52, 0.75, fbm(7, octaves=2, seed=seed + 4))
    color = ramp(0.52 + 0.34 * beds + 0.16 * n + 0.07 * grain(seed), *tones)
    return color * (1 - 0.22 * pits)[..., None], 0.5 * beds + 0.2 * n - 0.4 * pits, 0.10 + 0.03 * n


def red_sandstone(seed):
    return sandstone(seed, ("8a4523", "a9572c", "bd6a37", "cf8450"))


def slate(seed):
    wy = Y + 0.05 * noise(2, 2, seed=seed) + 0.012 * noise(7, 7, seed=seed + 1)
    sheets = (wy * 7 + 0.4 * noise(2, 5, seed=seed + 2)) % 1
    step = smooth(0.0, 0.22, sheets)
    n = fbm(3, 9, octaves=3, seed=seed + 3)
    color = ramp(0.45 + 0.34 * n + 0.18 * (step - 0.6) + 0.04 * grain(seed), "31363f", "444b56", "59616d", "6d7680")
    return color, 0.35 * n + 0.75 * sheets * 0.6 * step, 0.40 + 0.12 * n


def marble(seed):
    wx, wy = X + 0.16 * fbm(2, octaves=3, seed=seed), Y + 0.16 * fbm(2, octaves=3, seed=seed + 1)
    v = np.abs(noise(2, 2, seed=seed + 2, x=wx % 1, y=wy % 1))
    vein = smooth(0.11, 0.0, v) + 0.5 * smooth(0.07, 0.0, np.abs(noise(4, 4, seed=seed + 3, x=wx % 1, y=wy % 1)))
    n = fbm(3, octaves=3, seed=seed + 4)
    color = mix(ramp(0.6 + 0.35 * n, "cfcdca", "e4e2de", "f3f1ed"), rgb("8b8d96"), np.clip(vein, 0, 1) * 0.72)
    return color, 0.12 * n - 0.10 * np.clip(vein, 0, 1), 0.52 + 0.06 * n


def basalt(seed, top=False):
    if top:
        c = cells(3, 4, seed=seed, jitter=0.45)
        gap = smooth(0.13, 0.02, c.edge)
        n = fbm(6, octaves=3, seed=seed + 1)
        color = ramp(0.5 + 0.25 * (c.value(seed + 2) - 0.5) + 0.3 * n, "35363c", "494a50", "5d5e63")
        return mix(color, rgb("1d1d22"), gap * 0.9), 0.3 * n + 0.8 * smooth(0, 0.3, c.edge), 0.28 + 0.05 * n
    wx = X + 0.02 * noise(3, 5, seed=seed)
    u = (wx * 4) % 1
    column = np.floor(wx * 4).astype(int) % 4
    tone = np.random.default_rng(seed).random(4)[column]
    joint = smooth(0.12, 0.0, np.minimum(u, 1 - u))
    level = (Y * 3 + tone * 2.0) % 1
    joint2 = smooth(0.06, 0.0, np.minimum(level, 1 - level))
    n = fbm(6, 4, octaves=4, seed=seed + 1)
    color = ramp(0.46 + 0.3 * n + 0.28 * (tone - 0.5), "32333a", "47484f", "5c5d63", "6d6d70")
    return mix(color, rgb("1e1e23"), np.maximum(joint * 0.9, joint2 * 0.6)), 0.25 * n + 0.9 * np.sin(np.pi * u) ** 0.5 - 0.3 * joint2, 0.26 + 0.05 * n


def tuff(seed):
    n = fbm(4, octaves=5, seed=seed)
    c = cells(6, seed=seed + 1, jitter=1.0)
    clast = smooth(0.42, 0.30, c.d1) * smooth(0.45, 0.55, c.value(seed + 2))
    shade = c.value(seed + 3)
    color = ramp(0.5 + 0.42 * n + 0.05 * grain(seed), "55594f", "6b6e63", "808176", "8e8d82")
    color = mix(color, ramp(shade, "8a7565", "9c9c8e", "4b4d4a"), clast * 0.75)
    return color, 0.55 * n + 0.35 * clast, 0.13 + 0.03 * n


def gneiss(seed):
    wy = Y + 0.09 * noise(2, 2, seed=seed) + 0.035 * noise(4, 3, seed=seed + 1)
    b = noise(1, 6, seed=seed + 2, y=wy % 1) + 0.55 * noise(2, 12, seed=seed + 3, y=wy % 1)
    n = fbm(10, octaves=2, seed=seed + 4)
    color = ramp(0.5 + 0.52 * b + 0.12 * n + 0.06 * grain(seed), "2f3238", "55575c", "8b8782", "bdb5a9")
    return color, 0.35 * b + 0.25 * n, 0.34 + 0.12 * b


ROCK = dict(stone=stone, granite=granite, diorite=diorite, andesite=andesite, limestone=limestone, sandstone=sandstone, red_sandstone=red_sandstone,
            slate=slate, marble=marble, basalt=basalt, tuff=tuff, gneiss=gneiss)


def raw(name, **kw):
    color, h, gloss = ROCK[name](seed_of(name), **kw)
    return Material(color, h, gloss, porous=0.25 if "sand" not in name else 0.6)


for _r in ROCKS:
    if _r != "basalt":
        define(_r, lambda r=_r: raw(r))
define("basalt_side", lambda: raw("basalt"))
define("basalt_top", lambda: raw("basalt", top=True))


def sandstone_top(name):
    red = name.startswith("red")
    seed = seed_of(name)
    n = fbm(5, octaves=4, seed=seed)
    tones = ("9c4f28", "b7622f", "c9773f") if red else ("c9a96d", "dcc189", "ead6a6")
    return Material(ramp(0.5 + 0.4 * n + 0.1 * grain(seed), *tones), 0.35 * n, 0.1, porous=0.6)


TEXTURES["sandstone_top"] = TEXTURES["red_sandstone_top"] = sandstone_top


# --- masonry ----------------------------------------------------------------------------------------------------------
def bricks_layout(rows, columns, offset=0.5, gap=0.55, soft=0.9, wobble=0.0, seed=0):
    """-> (inside 0..1, bevel 0..1, brick number, row) for a wall that tiles; sizes in texels"""
    wx = X * T + wobble * noise(4, seed=seed + 50)
    wy = Y * T + wobble * noise(4, seed=seed + 51)
    row_h, col_w = T / rows, T / columns
    row = np.floor(wy / row_h).astype(int) % rows
    sx = wx + (row % 2) * offset * col_w
    col = np.floor(sx / col_w).astype(int) % columns
    dx = np.minimum(sx % col_w, col_w - sx % col_w)
    dy = np.minimum(wy % row_h, row_h - wy % row_h)
    d = np.minimum(dx, dy) - gap
    return smooth(-0.25, 0.25, d), smooth(0, soft, d), row * columns + col, row


def masonry(name, rock, rows=4, columns=2, mortar="6e6a63", gap=0.5, depth=1.0, mossy=0.0, cracked=0.0):
    seed = seed_of(name)
    color, h, gloss = ROCK[rock](seed_of(rock) + 3) if rock in ROCK else rock(seed)
    inside, bevel, number, _ = bricks_layout(rows, columns, gap=gap, wobble=0.35, seed=seed)
    r = np.random.default_rng(seed)
    tone = 0.86 + 0.26 * r.random(rows * columns)[number]
    tilt = (r.random(rows * columns)[number] - 0.5) * 0.3
    color = color * tone[..., None]
    if cracked:
        c = cracks(seed + 4, 2, 0.10, 0.09) * cracked
        color, h, bevel = mix(color, color * 0.35, c), h - 1.0 * c, bevel * (1 - 0.3 * c)
    n = fbm(8, octaves=2, seed=seed + 6)
    m = rgb(mortar) * (1 + 0.16 * n)[..., None]
    color = mix(m, color, inside)
    height = mix(-0.75 + 0.15 * n, 0.45 * h + 0.55 * bevel + tilt, inside)
    gloss = mix(0.08, gloss + 0.06, inside)
    if mossy:
        color, height, gloss = grow_moss(color, height, gloss, seed, mossy)
    return Material(color, height, gloss, porous=0.3, depth=depth)


def grow_moss(color, height, gloss, seed, amount):
    n = fbm(3, octaves=4, seed=seed + 70, gain=0.6)
    low = blur(height, 5) - height
    m = smooth(0.30 - amount * 0.45, 0.45 - amount * 0.35, n + 0.45 * low)
    fuzz = noise(20, seed=seed + 71)
    moss = ramp(0.5 + 0.4 * fbm(6, octaves=3, seed=seed + 72) + 0.25 * fuzz, "2f4418", "4a6424", "6a8434", "89a04a")
    return mix(color, moss, m), height + m * (0.30 + 0.25 * fuzz), mix(gloss, 0.08, m)


BRICK = {"stone": ("5f5e5b", 0.4), "granite": ("6d564d", 0.35), "diorite": ("8f8e8b", 0.35), "andesite": ("5f6262", 0.35), "limestone": ("948a74", 0.4),
         "sandstone": ("a3865a", 0.4), "red_sandstone": ("7a4126", 0.4), "slate": ("23272e", 0.35), "marble": ("a8a6a4", 0.3), "basalt": ("222227", 0.4),
         "tuff": ("4b4e46", 0.4), "gneiss": ("3a3b3e", 0.4)}
for _r in ROCKS[1:]:
    define(_r + "_bricks", lambda r=_r: masonry(r + "_bricks", r, mortar=BRICK[r][0], gap=BRICK[r][1], rows=4, columns=2))
define("stone_bricks", lambda: masonry("stone_bricks", "stone", rows=2, columns=1, gap=0.45, mortar="55544f"))
define("mossy_stone_bricks", lambda: masonry("stone_bricks", "stone", rows=2, columns=1, gap=0.45, mortar="55544f", mossy=0.55))
define("cracked_stone_bricks", lambda: masonry("stone_bricks", "stone", rows=2, columns=1, gap=0.45, mortar="55544f", cracked=1.0))


def polished(name):
    rock = name.replace("polished_", "")
    color, h, gloss = ROCK[rock](seed_of(rock) + 1, **({"top": True} if rock == "basalt" else {}))
    d = np.minimum(np.minimum(X, 1 - X), np.minimum(Y, 1 - Y)) * T
    rim = smooth(1.1, 0.4, d)
    color = mix(color, blur(color, 2.5), 0.45)
    color = color * (1.06 - 0.24 * rim)[..., None]
    return Material(color, 0.10 * h + 0.5 * smooth(0, 1.3, d), 0.62 + 0.06 * gloss, porous=0.05, shade=0.35)


for _r in ROCKS[1:]:
    TEXTURES["polished_" + _r] = polished


@texture("smooth_stone")
def smooth_stone(name):
    color, h, _ = stone(seed_of("stone") + 1)
    d = np.minimum(np.minimum(X, 1 - X), np.minimum(Y, 1 - Y)) * T
    color = mix(color, np.full(3, 0.62), 0.55) * (1.02 - 0.20 * smooth(1.1, 0.5, d))[..., None]
    return Material(color, 0.15 * h + 0.45 * smooth(0, 1.2, d), 0.42, porous=0.15)


@texture("chiseled_stone_bricks")
def chiseled(name):
    """a flower of four petals in a ring, in relief on a cut slab"""
    color, h, g = stone(seed_of("stone") + 2)
    x, y = X * T - 8, Y * T - 8
    r, away = np.maximum(np.abs(x), np.abs(y)), np.hypot(x, y)
    groove = smooth(0.55, 0.1, np.abs(r - 7.0))
    u, v = np.maximum(np.abs(x), np.abs(y)), np.minimum(np.abs(x), np.abs(y))    # one petal, turned to all four sides
    petal = smooth(0.25, -0.25, v - 1.45 * np.sin(np.pi * np.clip((u - 0.9) / 3.4, 0, 1)) ** 0.8) * (u > 0.9)
    figure = np.maximum.reduce([petal * (1 - 0.35 * smooth(0.45, 0.1, v)), smooth(0.95, 0.55, away), smooth(0.62, 0.3, np.abs(away - 5.5))])
    ground = smooth(6.5, 6.2, r) * (1 - figure)
    c = color * (1 - 0.34 * ground - 0.5 * groove + 0.10 * figure)[..., None]
    return Material(c, 0.3 * h + 0.9 * figure - 0.5 * ground - 0.8 * groove, 0.3)


def cobble(name, mossy=0.0):
    seed = seed_of("cobblestone")
    wx, wy = X + 0.02 * noise(6, seed=seed), Y + 0.02 * noise(6, seed=seed + 1)
    c = cells(4, seed=seed + 2, jitter=0.75, x=wx % 1, y=wy % 1)
    color, h, _ = stone(seed + 3)
    tone = 0.76 + 0.44 * c.value(seed + 4)
    warm = c.value(seed + 5)
    color = color * tone[..., None] * mix(rgb("f4f6ff"), rgb("fff0dd"), warm)
    gap = smooth(0.16, 0.04, c.edge)
    dome = np.sqrt(np.clip(smooth(0, 0.55, c.edge), 0, 1))
    color = mix(color, rgb("37352f") * (1 + 0.2 * noise(12, seed=seed))[..., None], gap * 0.92)
    height, gloss = 1.25 * dome + 0.30 * h, 0.22 + 0.05 * h
    if mossy:
        color, height, gloss = grow_moss(color, height, gloss, seed, mossy)
    return Material(color, height, gloss)


define("cobblestone", lambda: cobble("cobblestone"))
define("mossy_cobblestone", lambda: cobble("mossy_cobblestone", 0.62))


def clay_brick(seed):
    n = fbm(6, octaves=3, seed=seed)
    return ramp(0.5 + 0.4 * n + 0.1 * grain(seed), "7d3a2a", "95493a", "a85a45", "b96e55"), 0.6 * n, 0.14 + 0.03 * n


define("bricks", lambda: masonry("bricks", clay_brick, rows=4, columns=2, mortar="a49a8c", gap=0.5))


def mud_brick(seed):
    n = fbm(5, octaves=4, seed=seed)
    straw = smooth(0.72, 0.9, ridged(9, 4, 2, seed=seed + 1))
    c = mix(ramp(0.5 + 0.45 * n, "705440", "88684f", "9c7b5e"), rgb("c2a878"), straw * 0.5)
    return c, 0.5 * n + 0.2 * straw, 0.08 + 0 * n


define("mud_bricks", lambda: masonry("mud_bricks", mud_brick, rows=4, columns=2, mortar="59422f", gap=0.45))


@texture("marble_pillar", "marble_pillar_top")
def pillar(name):
    color, h, g = marble(seed_of("marble") + 4)
    if name.endswith("top"):
        r = np.hypot(X * T - 8, Y * T - 8)
        ring = smooth(0.45, 0, np.abs(r - 5.6)) + smooth(0.4, 0, np.abs(r - 2.4))
        return Material(mix(color, color * 0.62, np.clip(ring, 0, 1)), -0.6 * np.clip(ring, 0, 1) + 0.1 * h, 0.55, porous=0.05)
    flute = np.abs(np.sin(X * np.pi * 5))
    return Material(color * (0.68 + 0.36 * flute)[..., None], 0.9 * flute + 0.1 * h, 0.52, porous=0.05)


@texture("cut_sandstone", "chiseled_sandstone")
def cut_sandstone(name):
    color, h, g = sandstone(seed_of("sandstone") + 5)
    y, x = Y * T, X * T
    if name.startswith("cut"):
        line = smooth(0.5, 0.1, np.abs(y - 5.3)) + smooth(0.5, 0.1, np.abs(y - 10.7)) + smooth(0.9, 0.3, np.minimum(y, 16 - y))
    else:   # a carved sun over a wavy band
        r, a = np.hypot(x - 8, y - 7), np.arctan2(y - 7, x - 8)
        rays = smooth(0.35, 0.8, np.abs(np.sin(a * 4))) * smooth(2.8, 3.2, r) * smooth(5.6, 5.1, r)
        line = smooth(0.4, 0.0, np.abs(r - 2.2)) + rays + smooth(0.45, 0.1, np.abs(y - 13.8 + 0.7 * np.sin(x * np.pi / 2)))
    line = np.clip(line, 0, 1)
    return Material(mix(color, color * 0.62, line), 0.25 * h - 0.75 * line, 0.12, porous=0.5)


# --- odd rocks --------------------------------------------------------------------------------------------------------
@texture("bedrock")
def bedrock(name):
    s = seed_of(name)
    c = cells(4, seed=s, jitter=1.0)
    n = fbm(5, octaves=4, seed=s + 1, gain=0.65)
    color = ramp(0.45 + 0.40 * n + 0.45 * (c.value(s + 2) - 0.5), "17181b", "303236", "4a4c51", "75767a")
    return Material(mix(color, rgb("0c0d10"), smooth(0.12, 0.02, c.edge) * 0.8), 0.9 * n + 0.8 * c.value(s + 3), 0.35, depth=1.2)


@texture("obsidian")
def obsidian(name):
    s = seed_of(name)
    c = cells(4, seed=s, jitter=1.0)      # conchoidal flakes
    f = c.value(s + 1) * 2 - 1
    ripple = np.sin(c.d1 * 16) * 0.12
    glint = smooth(0.55, 0.8, fbm(4, octaves=3, seed=s + 2))
    color = mix(ramp(0.45 + 0.4 * f + 0.3 * ripple, "0b0912", "1a1427", "2b2140"), rgb("5a4688"), glint * 0.6)
    return Material(color, 0.6 * f * (c.dx + c.dy) + ripple, 0.86 + 0.06 * f, f0=0.05, porous=0.0, crisp=0.7)


@texture("magma")
def magma(name):
    s = seed_of(name)
    c = cells(4, seed=s, jitter=0.9, x=(X + 0.03 * noise(6, seed=s + 1)) % 1, y=(Y + 0.03 * noise(6, seed=s + 2)) % 1)
    heat = smooth(0.24, 0.0, c.edge) * (0.7 + 0.5 * noise(3, seed=s + 3))
    heat = np.clip(heat, 0, 1)
    n = fbm(6, octaves=3, seed=s + 4)
    crust = ramp(0.5 + 0.45 * n, "24181a", "3b2725", "523630")
    fire = ramp(heat, "5e1808", "c23a08", "ff8a1c", "ffd86b")
    return Material(mix(crust, fire, smooth(0.12, 0.4, heat)), 0.9 * smooth(0, 0.4, c.edge) + 0.25 * n, 0.2, glow=heat * 0.95, shade=0.3)


@texture("scoria")
def scoria(name):
    s = seed_of(name)
    n = fbm(5, octaves=4, seed=s)
    c = cells(8, seed=s + 1, jitter=1.0)
    hole = smooth(0.40, 0.22, c.d1) * smooth(0.35, 0.45, c.value(s + 2))
    color = ramp(0.5 + 0.5 * n + 0.08 * grain(s), "3c2826", "553734", "6e4740", "83574c")
    return Material(mix(color, rgb("20161a"), hole * 0.85), 0.5 * n - 0.9 * hole, 0.10, porous=0.8)


@texture("chalk")
def chalk(name):
    s = seed_of(name)
    n, beds = fbm(4, octaves=4, seed=s), noise(1, 6, seed=s + 1)
    return Material(ramp(0.62 + 0.3 * n + 0.12 * beds, "c9c7be", "dedcd4", "f0eee8", "faf9f5"), 0.4 * n + 0.2 * beds, 0.06, porous=0.9)


@texture("travertine")
def travertine(name):
    s = seed_of(name)
    wy = Y + 0.03 * noise(3, 2, seed=s)
    beds = noise(1, 9, seed=s + 1, y=wy % 1)
    pores = smooth(0.35, 0.6, noise(8, 18, seed=s + 2, y=wy % 1))
    color = mix(ramp(0.55 + 0.45 * beds, "bfa384", "d3bc9f", "e6d6bf", "f1e7d7"), rgb("9a7f63"), pores * 0.6)
    return Material(color, 0.3 * beds - 0.6 * pores, 0.24, porous=0.5)


@texture("sulfur")
def sulfur(name):
    s = seed_of(name)
    c = cells(7, seed=s, jitter=1.0)
    n = fbm(6, octaves=3, seed=s + 1)
    f = c.value(s + 2)
    return Material(ramp(0.35 + 0.45 * f + 0.25 * n, "9c8a1e", "c8b42c", "e6d64a", "f6ee8c"), 0.8 * f + 0.2 * n, 0.35, skin=0.2)


@texture("salt")
def salt(name):
    s = seed_of(name)
    n = fbm(6, octaves=4, seed=s)
    c = cells(12, seed=s + 1, jitter=1.0)
    return Material(ramp(0.6 + 0.3 * n + 0.16 * (c.value(s + 2) - 0.5), "cfc7c0", "e6e0da", "f5f1ee", "ffffff"), 0.35 * n + 0.3 * c.value(s + 3), 0.42, skin=0.25)


@texture("ash")
def ash(name):
    s = seed_of(name)
    n = fbm(5, octaves=5, seed=s, gain=0.62)
    c = cells(10, seed=s + 1, jitter=1.0)
    clinker = smooth(0.86, 0.94, c.value(s + 2)) * smooth(0.5, 0.35, c.d1)
    color = mix(ramp(0.5 + 0.42 * n + 0.08 * grain(s), "4c4a4b", "636061", "7a7676", "8d8987"), rgb("2b2829"), clinker * 0.8)
    return Material(color, 0.45 * n + 0.3 * clinker, 0.05, porous=1.0)


# --- ores -------------------------------------------------------------------------------------------------------------
ORES = {  # colours; gloss; f0 or metal; glow; grains across the texture and how far they keep to the seam
    "coal": (("0d0e11", "1d1f24", "34373f", "565a64"), 0.52, 0.05, None, 0, 7, 1.75),
    "copper": (("6f3a22", "b0603a", "dd9064", "6fa58c"), 0.60, None, "copper", 0, 9, 1.35),
    "iron": (("7d5d49", "b58a6d", "d9b498", "f0dac6"), 0.50, None, "iron", 0, 9, 1.35),
    "gold": (("8d6118", "d3a033", "f3cf5c", "fff2b0"), 0.76, None, "gold", 0, 11, 0.95),
    "lapis": (("142a6b", "2747a6", "4a70cf", "86a4ec"), 0.45, 0.05, None, 0, 12, 1.75),
    "ruby": (("56091a", "a01730", "d83a52", "ffa0a8"), 0.88, 0.08, None, 0.05, 8, 0.95),
    "emerald": (("0a4f2f", "1d8f55", "45c985", "b0f7d0"), 0.90, 0.06, None, 0.04, 8, 0.95),
    "diamond": (("2f7f8c", "5fbfca", "a5ecef", "f0ffff"), 0.95, 0.17, None, 0.05, 8, 0.95),
}


def ore(kind, host):
    """angular grains strung along seams that bend and fork"""
    seed = seed_of(kind + "_ore")
    color, h, gloss = ROCK[host](seed_of(host))
    cols, og, of, metal, glow, many, near = ORES[kind]
    r = np.random.default_rng(seed)
    lines = []
    for i in range(3):
        x, y, a = r.random() * T, (i + r.random()) * T / 3, (r.random() - 0.5) * 1.6 + (np.pi if r.random() < 0.5 else 0)
        for k in range(r.integers(2, 4)):
            n = 2.2 + 1.6 * r.random()
            x1, y1 = x + n * np.cos(a), y + n * np.sin(a)
            lines.append((x, y, x1, y1))
            if r.random() < 0.5:
                b = a + (1.1 if r.random() < 0.5 else -1.1)
                lines.append((x1, y1, x1 + 1.6 * np.cos(b), y1 + 1.6 * np.sin(b)))
            x, y, a = x1, y1, a + (r.random() - 0.5) * 1.7
    f = cells(many, seed=seed + 3, jitter=1.0)
    away = strokes(lines, wrap=True, x=(X - f.dx / many) * T, y=(Y - f.dy / many) * T)    # of the middle of each grain
    chosen = (away < near * (0.75 + 0.5 * f.value(seed + 5))) | (f.value(seed + 6) > 0.965)
    body = chosen * smooth(0.02, 0.14, f.edge)
    facet = f.value(seed + 4)
    slant = np.clip(-(f.dx + f.dy) * 0.9, -0.5, 0.5)           # every grain catches the light on its upper left
    c = ramp(0.34 + 0.40 * (facet - 0.35) + 0.52 * slant, *cols)
    seat = np.clip(blur(body, 3.5) * 1.5, 0, 1) * (1 - body)   # the rock is darker where it holds the ore
    color = mix(color * (1 - 0.40 * seat)[..., None], c, body)
    height = mix(0.55 * h - 0.25 * seat, 0.5 + 0.5 * facet + 0.5 * slant, body)
    return Material(color, height, mix(gloss, og, body), f0=0.04 if of is None else mix(0.04, of, body), metal=body if metal else None, metal_kind=metal or "iron",
                    porous=0.2, glow=body * glow * facet, crisp=0.65)


for _o in ORES:
    for _r in ROCKS:
        define(f"{_o}_ore_{_r}", lambda o=_o, r=_r: ore(o, r))


# --- crystals ---------------------------------------------------------------------------------------------------------
CRYSTALS = {"amethyst": ("3d1f73", "7a45c4", "b98bee", "ecd9ff"), "aquamarine": ("0f5d6e", "2ba0ad", "7fdce0", "dcfbff"),
            "citrine": ("8a4a08", "d18a1c", "f3bf4a", "fff0b8"), "rose_quartz": ("8f3f5c", "cf7f98", "f0b3c2", "ffe6ec")}


def crystal_block(kind):
    s = seed_of(kind)
    c = cells(5, seed=s, jitter=1.0)
    a = c.value(s + 1) * 2 * np.pi
    facet = np.cos(a) * c.dx + np.sin(a) * c.dy           # every cell is a tilted plane
    t = 0.30 + 0.38 * c.value(s + 2) + 0.42 * facet + 0.22 * smooth(0.10, 0, c.edge)
    return Material(ramp(t, *CRYSTALS[kind]), 1.3 * facet + 0.4 * c.value(s + 3), 0.90, f0=0.06, skin=0.75, glow=0.22 + 0.4 * np.clip(t - 0.4, 0, 1), porous=0, shade=0.2)


def crystal_cluster(kind):
    p = Paint(seed_of(kind) + 5)
    dark, mid, light, white = (rgb(c) for c in CRYSTALS[kind])
    for x0, x1, top, w in ((4.2, 1.8, 6.2, 1.3), (12.0, 14.6, 7.2, 1.2), (6.0, 4.8, 2.6, 1.6), (10.4, 11.6, 3.8, 1.5), (8.2, 8.3, 0.4, 1.9)):
        shoulder = top + 2.6
        lx = x0 + (x1 - x0) * (16 - shoulder) / (16 - top)
        p.poly([(x0 - w, 16.4), (lx - w, shoulder), (x1, top), (x1, top), (lx, shoulder), (x0, 16.4)], mix(mid, light, 0.35), light=0.3, height=0.7, gloss=0.92, glow=0.42, skin=0.8, f0=0.07)
        p.poly([(x0, 16.4), (lx, shoulder), (x1, top), (lx + w, shoulder), (x0 + w, 16.4)], mix(dark, mid, 0.55), light=0.3, height=0.3, gloss=0.92, glow=0.30, skin=0.8, f0=0.07)
        p.line([(x0 - 0.1, 15.6), (lx, shoulder), (x1, top + 0.4)], 0.32, 0.25, white, gloss=0.95, glow=0.65, skin=0.8)
    return p.material(crisp=0.3)


for _c in CRYSTALS:
    define(_c + "_block", lambda c=_c: crystal_block(c))
    define(_c + "_cluster", lambda c=_c: crystal_cluster(c))


@texture("stalactite")
def stalactite(name):
    color, h, g = limestone(seed_of(name))
    rings = noise(3, 9, seed=seed_of(name) + 1)
    return Material(color * rgb("e6d8c4") * (1 + 0.12 * rings)[..., None], 0.5 * h + 0.5 * rings, 0.42, porous=0.2)


@texture("icicle")
def icicle(name):
    s = seed_of(name)
    n = fbm(6, 2, octaves=3, seed=s)
    return Material(ramp(0.55 + 0.45 * n, "8fc0de", "b8dcee", "e4f6ff"), 0.5 * n, 0.92, f0=0.03, skin=0.6)
