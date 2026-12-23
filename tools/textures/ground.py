"""Soil, sand, snow, ice, liquids."""
import numpy as np

from core import *


def dirt_base(seed, tones=("483629", "614a38", "796049", "927a62"), pebbles=0.9, lumps=1.0):
    """crumbly earth with stones and bits of root -> colour, height, gloss"""
    n = fbm(5, octaves=5, seed=seed, gain=0.62)
    c = cells(7, seed=seed + 1, jitter=1.0)
    clod = np.sqrt(np.clip(smooth(0.0, 0.5, c.edge), 0, 1))
    t = 0.46 + 0.36 * n + 0.22 * (c.value(seed + 2) - 0.5) + 0.12 * (clod - 0.6) + 0.07 * grain(seed)
    color = ramp(t, *tones)
    h = lumps * (0.55 * clod + 0.35 * n + 0.3 * c.value(seed + 3))
    p = cells(5, seed=seed + 4, jitter=1.0)
    stone = smooth(0.26, 0.18, p.d1) * (p.value(seed + 5) > pebbles - 0.12)
    color = mix(color, ramp(p.value(seed + 6), "6b5a47", "84735e", "786b5a") * (1 + 0.2 * (p.dx + p.dy) * -1.4)[..., None], stone * 0.85)   # of the colour of the soil
    h = h + stone * (0.5 + 0.5 * np.sqrt(np.clip(1 - (p.d1 / 0.3) ** 2, 0, 1)))
    root = smooth(0.965, 0.99, ridged(3, 5, 2, seed=seed + 7)) * smooth(0.1, 0.4, noise(3, seed=seed + 8))
    color = mix(color, rgb("b0946a"), root * 0.55)
    return color, h, 0.10 + 0.14 * stone


@texture("dirt")
def dirt(name):
    c, h, g = dirt_base(seed_of("dirt"))
    return Material(c, h, g, porous=0.8)


@texture("coarse_dirt")
def coarse_dirt(name):
    s = seed_of(name)
    c, h, g = dirt_base(s, ("463426", "614a35", "7a6148", "94795a"))
    p = cells(9, seed=s + 20, jitter=1.0)
    stone = smooth(0.44, 0.34, p.d1) * (p.value(s + 21) > 0.48)
    c = mix(c, ramp(p.value(s + 22), "5d4d3c", "7c6a54", "927f67") * (1 - 0.35 * (p.dx + p.dy))[..., None], stone)
    return Material(c, h + stone * 0.9 * np.sqrt(np.clip(1 - (p.d1 / 0.45) ** 2, 0, 1)), 0.1 + 0.14 * stone, porous=0.8)


@texture("permafrost")
def permafrost(name):
    s = seed_of(name)
    c, h, g = dirt_base(s, ("3d3835", "585350", "736e69", "8f8a86"))
    vein = smooth(0.90, 0.97, ridged(3, 3, 2, seed=s + 9))
    return Material(mix(c, rgb("cfe3ee"), vein * 0.85), h * (1 - 0.5 * vein), mix(g, 0.75, vein), porous=0.3)


@texture("mud")
def mud(name):
    s = seed_of(name)
    n = fbm(4, octaves=5, seed=s)
    puddle = smooth(-0.05, -0.35, n)
    c = ramp(0.5 + 0.45 * n + 0.05 * grain(s), "2e251e", "42352a", "574738", "6b5945")
    return Material(c, 0.8 * np.maximum(n, -0.25), mix(0.34, 0.90, puddle), porous=0.9)


@texture("clay")
def clay(name):
    s = seed_of(name)
    n = fbm(3, 4, octaves=4, seed=s)
    smear = noise(2, 9, seed=s + 1)
    return Material(ramp(0.52 + 0.32 * n + 0.14 * smear + 0.04 * grain(s), "7f8796", "969eab", "abb2bd", "bcc2cb"), 0.35 * n + 0.2 * smear, 0.44 + 0.08 * n, porous=0.5)


@texture("gravel")
def gravel(name):
    s = seed_of(name)
    c = cells(6, seed=s, jitter=0.95)
    v, w = c.value(s + 1), c.value(s + 2)
    dome = np.sqrt(np.clip(smooth(0.0, 0.52, c.edge), 0, 1))
    color = ramp(v, "5d5a57", "7d7872", "8f8b89", "a69c8d", "8a7a6b", "b1adaa") * (0.82 + 0.3 * w)[..., None]
    color = color * (1 + 0.14 * fbm(9, octaves=2, seed=s + 3))[..., None]
    color = mix(rgb("3a3632"), color, smooth(0.02, 0.18, c.edge))
    return Material(color, 1.3 * dome * (0.6 + 0.5 * w), 0.20 + 0.14 * v, porous=0.5)


def sand_of(name, tones, sparkle="fff8dd"):
    s = seed_of(name)
    ripple = noise(2, 5, seed=s, x=X, y=(Y + 0.05 * noise(2, seed=s + 1)) % 1)
    n = fbm(6, octaves=3, seed=s + 2)
    g = grain(s + 3)
    color = ramp(0.5 + 0.20 * ripple + 0.16 * n + 0.17 * g, *tones)
    fleck = smooth(0.90, 0.95, np.abs(grain(s + 4)))
    color = mix(color, rgb(sparkle), fleck * (grain(s + 4) > 0) * 0.5)
    return Material(color, 0.35 * ripple + 0.15 * n + 0.10 * g, 0.12 + 0.25 * fleck, porous=1.0, crisp=0.25)


define("sand", lambda: sand_of("sand", ("c2a673", "d5bd89", "e2ce9d", "eedfb6")))
define("red_sand", lambda: sand_of("red_sand", ("98461f", "b05a2a", "c26d38", "d5854d"), "f3b483"))
define("black_sand", lambda: sand_of("black_sand", ("1f2024", "2f3035", "404147", "58595f"), "a9acb8"))


@texture("snow")
def snow(name):
    s = seed_of(name)
    n = fbm(4, octaves=4, seed=s)
    glint = smooth(0.93, 0.97, grain(s + 1))
    return Material(ramp(0.62 + 0.36 * n + 0.05 * grain(s + 2), "d3e0ee", "e6eef7", "f4f8fc", "ffffff"), 0.42 * n, 0.32 + 0.5 * glint, skin=0.55, crisp=0.3)


def ice_of(name, tones, cracks_, gloss, alpha=1.0):
    s = seed_of(name)
    n = fbm(3, octaves=4, seed=s)
    wx, wy = (X + 0.08 * noise(3, seed=s + 1)) % 1, (Y + 0.08 * noise(3, seed=s + 2)) % 1
    c = cells(3, seed=s + 3, x=wx, y=wy)
    line = smooth(0.05, 0.0, c.edge) * cracks_
    bubbles = cells(9, seed=s + 4, jitter=1.0)
    b = smooth(0.22, 0.12, bubbles.d1) * (bubbles.value(s + 5) > 0.72)
    color = ramp(0.5 + 0.45 * n + 0.25 * (c.value(s + 6) - 0.5), *tones)
    color = mix(color, rgb("f4fbff"), np.clip(line * 0.75 + b * 0.5, 0, 1))
    return Material(color, 0.15 * n - 0.25 * line, gloss, f0=0.025, skin=0.7, alpha=np.clip(alpha + 0.25 * line + 0.2 * b, 0, 1) if alpha < 1 else 1.0, porous=0)


define("ice", lambda: ice_of("ice", ("7fb4dc", "9ac8e8", "b9dcf2"), 1.0, 0.94, 0.62))
define("packed_ice", lambda: ice_of("packed_ice", ("86aedb", "a1c3e6", "bfd8f0"), 0.7, 0.82))
define("blue_ice", lambda: ice_of("blue_ice", ("2f74c4", "4a92dd", "76b4ee"), 0.35, 0.93))


# --- grass ------------------------------------------------------------------------------------------------------------
def turf(seed, n=150, length=2.6, lean=0.5):
    """a lawn from above: many short blades lying over each other -> tone 0..1, height"""
    r = np.random.default_rng(seed)
    tone, height = np.full((S, S), 0.22) + 0.10 * noise(4, seed=seed), np.zeros((S, S))
    for i in range(n):
        x, y, a = r.random() * T, r.random() * T, r.random() * 2 * np.pi
        l = length * (0.6 + 0.8 * r.random())
        dx, dy = np.cos(a) * l, np.sin(a) * l * (1 - lean * 0.4)
        t0 = 0.30 + 0.65 * (i / n) ** 0.8 * (0.55 + 0.45 * r.random())
        ux, uy = (X * T - x + T / 2) % T - T / 2, (Y * T - y + T / 2) % T - T / 2
        t = np.clip((ux * dx + uy * dy) / (l * l), 0, 1)
        d = np.hypot(ux - dx * t, uy - dy * t)
        w = 0.42 * (1 - 0.75 * t)
        inside = np.clip((w - d) * K / 1.4 + 0.5, 0, 1)
        tone += (t0 * (0.72 + 0.42 * t) - tone) * inside
        height += (0.25 + 0.9 * i / n + 0.35 * t - height) * inside
    return tone, height


@texture("grass_block_top")
def grass_top(name):
    s = seed_of(name)
    tone, h = turf(s)
    # nearly grey: the biome supplies the green
    color = ramp(tone + 0.05 * grain(s), "4d5444", "7f8674", "acb39e", "d3d9c4", "eceedb")
    return Material(color, 0.9 * h, 0.17, porous=0.4, skin=0.35, alpha=1.0, crisp=0.45)


def overhang(seed, depth=4.2):
    """the fringe hanging over the side: coverage and tone"""
    r = np.random.default_rng(seed)
    y = Y * T
    cover, tone, height = smooth(1.9, 1.2, y), np.full((S, S), 0.62) - 0.03 * y, np.full((S, S), 0.7)
    for i in range(34):
        x = (i + r.random()) / 34 * T
        l = depth * (0.35 + 0.75 * r.random() ** 1.3)
        sway = (r.random() - 0.5) * 1.4
        t = np.clip(y / l, 0, 1)
        dx = (X * T - x - sway * t * t + T / 2) % T - T / 2
        w = 0.62 * (1 - 0.8 * t)
        inside = np.clip((w - np.abs(dx)) * K / 1.4 + 0.5, 0, 1) * (y < l)
        t0 = 0.42 + 0.5 * r.random()
        tone += (t0 * (1.05 - 0.35 * t) - tone) * inside
        height += (0.7 + 0.6 * r.random() - height) * inside
        cover = np.maximum(cover, inside)
    return cover, tone, height


def soil_side(name, top, gloss=0.17, skin=0.35):
    """dirt with a growing layer on top; alpha marks what the biome tints"""
    s = seed_of(name)
    c, h, g = dirt_base(seed_of("dirt"))
    cover, tone, fringe = overhang(s)
    under = smooth(0, 3.2, Y * T - 1.0) * 0 + (1 - 0.35 * np.clip(blur(cover, 6) - cover, 0, 1))    # shadow below the fringe
    c = mix(c * under[..., None], top(tone, s), cover)
    return c, mix(h, fringe + 0.5, cover), mix(g, gloss, cover), cover


@texture("grass_block_side")
def grass_side(name):
    c, h, g, cover = soil_side(name, lambda t, s: ramp(t, "4d5444", "7f8674", "acb39e", "d3d9c4", "eceedb"))
    return Material(c, h, g, porous=0.7, alpha=cover, layered=True)


@texture("grass_block_snow")
def grass_snow(name):
    s = seed_of(name)
    c, h, g = dirt_base(seed_of("dirt"))
    line = (3.4 + 1.1 * noise(3, 1, seed=s, y=np.zeros_like(Y)) + 0.6 * noise(7, 1, seed=s + 1, y=np.zeros_like(Y)))
    cover = smooth(0.35, -0.35, Y * T - line)
    white = ramp(0.75 + 0.3 * fbm(5, octaves=3, seed=s + 2) - 0.22 * smooth(1.6, 0, line - Y * T), "bccfe2", "e3ecf6", "ffffff")
    return Material(mix(c * 0.92, white, cover), mix(h, 1.6 * np.ones_like(h), cover), mix(g, 0.35, cover), porous=0.6, layered=True)


def litter(seed, tones, needles=130):
    """a forest floor of needles and leaves"""
    r = np.random.default_rng(seed)
    c, h, _ = dirt_base(seed, ("38261a", "4d3523", "62462f", "785a3e"), pebbles=1.3)
    h = h * 0.4
    cols = [rgb(t) for t in tones]
    for i in range(needles):
        x, y, a = r.random() * T, r.random() * T, r.random() * np.pi
        l, w = 0.8 + 1.3 * r.random(), 0.17 + 0.16 * r.random()
        ux, uy = (X * T - x + T / 2) % T - T / 2, (Y * T - y + T / 2) % T - T / 2
        t = np.clip(ux * np.cos(a) + uy * np.sin(a), -l, l)
        d = np.hypot(ux - np.cos(a) * t, uy - np.sin(a) * t)
        inside = np.clip((w - d) * K / 1.4 + 0.5, 0, 1)
        c = mix(c, cols[r.integers(len(cols))] * (0.75 + 0.45 * r.random()), inside)
        h = h + inside * 0.10
    return c, h


@texture("podzol_top")
def podzol_top(name):
    c, h = litter(seed_of(name), ("7d4f26", "96642f", "6b4a2c", "5d6b33", "b0833f", "4f3820"))
    return Material(c, h, 0.12, porous=0.8, crisp=0.7)


@texture("podzol_side")
def podzol_side(name):
    c, h, g, cover = soil_side(name, lambda t, s: ramp(t, "4b2f18", "6d4723", "8d6030", "a87b3e"), gloss=0.1)
    return Material(c, h, g, porous=0.8, layered=True)


@texture("mycelium_top")
def mycelium_top(name):
    s = seed_of(name)
    n = fbm(5, octaves=4, seed=s)
    threads = np.maximum(smooth(0.93, 0.985, ridged(4, 4, 2, seed=s + 1)), smooth(0.94, 0.985, ridged(6, 6, 2, seed=s + 2)))
    c = cells(8, seed=s + 3, jitter=1.0)
    spore = smooth(0.26, 0.14, c.d1) * (c.value(s + 4) > 0.72)
    color = ramp(0.5 + 0.45 * n + 0.08 * grain(s), "4a4250", "655b69", "7f7480", "978c94")
    color = mix(mix(color, rgb("cfc4d3"), threads * 0.6), rgb("e4d9c4"), spore * 0.85)
    return Material(color, 0.5 * n + 0.4 * threads + 0.5 * spore, 0.14, skin=0.2)


@texture("mycelium_side")
def mycelium_side(name):
    c, h, g, cover = soil_side(name, lambda t, s: ramp(t, "4a4250", "6b606e", "8d818d", "b0a5ad"), gloss=0.12)
    return Material(c, h, g, porous=0.8, layered=True)


@texture("moss")
def moss(name):
    s = seed_of(name)
    c = cells(6, seed=s, jitter=1.0)
    puff = np.sqrt(np.clip(1 - c.d1 / 0.85, 0, 1))
    fuzz = noise(22, seed=s + 1)
    t = 0.18 + 0.52 * puff + 0.18 * fuzz + 0.2 * (c.value(s + 2) - 0.5) + 0.06 * grain(s)
    return Material(ramp(t, "26380f", "42601c", "5f8429", "85a83e", "adc75e"), 1.1 * puff + 0.35 * fuzz, 0.08, skin=0.4, porous=1.0)


@texture("glow_moss")
def glow_moss(name):
    s = seed_of(name)
    c = cells(6, seed=s, jitter=1.0)
    puff = np.sqrt(np.clip(1 - c.d1 / 0.85, 0, 1))
    fuzz = noise(22, seed=s + 1)
    tip = smooth(0.62, 0.95, puff + 0.2 * fuzz)
    color = ramp(0.15 + 0.7 * puff + 0.15 * fuzz, "0c2b2c", "14514e", "2b8c7c", "7fe3bd")
    return Material(color, 1.1 * puff + 0.3 * fuzz, 0.12, skin=0.4, glow=0.18 + 0.7 * tip)


@texture("farmland", "farmland_wet")
def farmland(name):
    wet = name.endswith("wet")
    s = seed_of("farmland")
    c, h, g = dirt_base(s, ("3c2718", "54381f", "6b4a2c", "7f5c3a") if not wet else ("21150e", "302014", "42301f", "54402b"), lumps=0.6)
    furrow = np.cos(Y * 2 * np.pi * 4 + 0.25 * noise(4, 2, seed=s + 5))
    return Material(c * (0.80 + 0.22 * furrow)[..., None], 0.9 * furrow + 0.35 * h, g + (0.30 if wet else 0), porous=0.9)


@texture("dirt_path_top")
def path_top(name):
    s = seed_of(name)
    c, h, g = dirt_base(s, ("7b5f3d", "927450", "a98a62", "bd9f76"), pebbles=1.0, lumps=0.45)
    return Material(c, 0.6 * h, g, porous=0.8)


@texture("dirt_path_side")
def path_side(name):
    c, h, g, cover = soil_side(name, lambda t, s: ramp(t, "7b5f3d", "9b7d57", "b89a70", "c9ac82"), gloss=0.1)
    return Material(c, h, g, porous=0.8, layered=True)


# --- liquids ----------------------------------------------------------------------------------------------------------
@texture("water")
def water(name):
    s = seed_of(name)
    n = fbm(3, octaves=3, seed=s)
    return Material(ramp(0.6 + 0.3 * n, "b9c9d4", "d6e4ec", "f2fbff"), 0.4 * n, 0.98, f0=0.02, porous=0, alpha=0.75)


@texture("lava")
def lava(name):
    s = seed_of(name)
    wx, wy = (X + 0.10 * noise(3, seed=s)) % 1, (Y + 0.10 * noise(3, seed=s + 1)) % 1
    c = cells(3, seed=s + 2, jitter=1.0, x=wx, y=wy)
    n = fbm(4, octaves=4, seed=s + 3, x=wx, y=wy)
    heat = np.clip(0.95 - 0.55 * smooth(0.10, 0.50, c.edge) * c.value(s + 4) + 0.35 * n, 0, 1)
    return Material(ramp(heat, "3a0f0a", "9c2206", "ea5a08", "ffa425", "ffe37e"), 0.5 * (1 - heat), 0.35, glow=np.clip(heat * 1.05, 0.12, 1), porous=0, shade=0.1)


@texture("thatch")
def thatch(name):
    s = seed_of(name)
    n = fbm(14, 3, octaves=3, seed=s)
    row = (Y * 3 + 0.12 * noise(6, 1, seed=s + 1)) % 1
    c = ramp(0.5 + 0.55 * n - 0.32 * smooth(0.75, 1.0, row) + 0.05 * grain(s), "6d5426", "9a7b3a", "bf9e55", "dcc07a")
    return Material(c, 0.6 * n + 0.9 * (1 - row), 0.14, porous=0.6)
