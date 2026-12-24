"""Hides and faces. Creatures are built from boxes with one texel per sixteenth of a block; a face is drawn in the upper
left corner of its sheet, exactly as large as the front of the head."""
import numpy as np

from core import *

NAMES = set()


def hide(name, tones, long=0.0, patch=None, gloss=0.18, skin=0.25, seed=0):
    """fur, wool or skin; long > 0 combs it downwards"""
    NAMES.add(name)

    def make(n):
        s = seed_of(n) + seed
        if long:
            f = 0.6 * noise(10, int(max(2, 6 / long)), seed=s) + 0.45 * noise(20, int(max(3, 9 / long)), seed=s + 1)
        else:
            f = 0.7 * fbm(5, octaves=4, seed=s) + 0.35 * noise(20, seed=s + 1)
        t = 0.52 + 0.42 * f - 0.14 * (Y - 0.4) + 0.05 * grain(s)
        c = ramp(t, *tones)
        if patch:
            m = smooth(0.02, 0.12, fbm(2, octaves=2, seed=s + 5) + patch[1])
            c = mix(c, ramp(t, *patch[0]), m)
        return Material(c, 0.55 * f, gloss, skin=skin, porous=0.5)
    TEXTURES[name] = make


def curls(name, tones):
    NAMES.add(name)

    def make(n):
        c = cells(6, seed=seed_of(n), jitter=0.9)
        puff = np.sqrt(np.clip(1 - c.d1 / 0.8, 0, 1))
        swirl = 0.5 + 0.5 * np.sin(c.d1 * 14 + c.value(3) * 6)
        return Material(ramp(0.12 + 0.62 * puff + 0.16 * swirl, *tones), 1.2 * puff + 0.2 * swirl, 0.06, skin=0.4, porous=0.9)
    TEXTURES[name] = make


def face(name, base):
    """-> decorator; the function paints onto the hide `base`"""
    NAMES.add(name)

    def reg(fn):
        def make(n):
            m = TEXTURES[base](base)
            p = Paint(seed_of(n))
            p.put(np.ones((S, S)), m.color, 0.3 * m.height, gloss=m.gloss, skin=m.skin)
            fn(p)
            return p.material(sprite=False, shade=0.3)
        TEXTURES[name] = make
        return fn
    return reg


def eye(p, x, y, w=0.95, h=0.95, white="efe9dc", iris="1a120d", glow=0.0):
    p.poly([(x - w, y - h), (x + w, y - h), (x + w, y + h), (x - w, y + h)], iris, height=0.4, gloss=0.9, glow=glow)
    if white:
        p.poly([(x - w, y - h), (x - w + 0.9, y - h), (x - w + 0.9, y - h + 0.9), (x - w, y - h + 0.9)], white, height=0.5, gloss=0.9, glow=glow)


curls("sheep_wool", ("8f8a7c", "bfb9a8", "e2dccb", "faf6ea"))
hide("sheep_skin", ("4b4038", "6b5d50", "8a7a69", "a3937f"))
hide("cow_hide", ("3a2013", "5b3520", "7a4b2e", "946040"), patch=(("bcae98", "d9cdb8", "ece3d2", "f8f2e6"), -0.02))
hide("cow_leg", ("3a2013", "5b3520", "7a4b2e", "946040"))
hide("boar_hide", ("2a1e17", "46342a", "65503f", "8a7058"), long=1.4)
hide("deer_fur", ("6b3f1f", "8f5a30", "b0784a", "cc9a6a"), long=0.8)
hide("deer_leg", ("4f3420", "6f4c30", "8d6644", "a98260"), long=0.8)
hide("antler", ("6a5538", "927a54", "b9a077", "d8c49c"), long=1.0, skin=0)
hide("hare_fur", ("6e5a44", "927a5e", "b39b7d", "d1bc9e"), long=0.6)
hide("hen_feathers", ("b9ad9a", "dcd2c0", "f0e9da", "ffffff"), long=0.8)
hide("hen_wing", ("6b3a1c", "8f552c", "b27643", "cf9a66"), long=0.8)
hide("hen_leg", ("a86a14", "d18c22", "eaad40", "f8cc70"), skin=0.1)
hide("comb", ("7c0f12", "b01c1e", "d53a34", "f0685c"), skin=0.5)
hide("wolf_fur", ("3f3e40", "62615f", "8b8882", "b9b4aa"), long=0.8)
hide("wolf_belly", ("8a857a", "aaa598", "c9c4b6", "e6e2d6"), long=0.8)
hide("trout_side", ("4a5a3c", "6f8258", "a3ad88", "dfe0cc"), gloss=0.7, skin=0.1)
hide("spider_shell", ("0f0d10", "211c22", "372f38", "55495a"), long=0.8, gloss=0.55, skin=0)
hide("player_skin", ("a06a4c", "c08a68", "d9a684", "ebc0a0"), gloss=0.3, skin=0.45)
hide("player_shirt", ("1f4a58", "2f6b7c", "45899a", "68a7b4"), long=0.9, skin=0.05)
hide("player_trousers", ("27303f", "374459", "4b5a72", "64748c"), long=0.9, skin=0.05)
hide("player_boots", ("2d1d12", "46301f", "61452e", "7d5c40"), gloss=0.35, skin=0)
hide("player_hair", ("23140b", "3a2414", "573820", "775030"), long=1.0, skin=0.1)


@face("sheep_face", "sheep_skin")      # 6 x 6
def _(p):
    eye(p, 0.95, 2.6), eye(p, 5.05, 2.6)
    p.poly([(1.6, 3.6), (4.4, 3.6), (4.4, 6.2), (1.6, 6.2)], "a89783", height=0.4)
    p.line([(2.4, 4.6), (3.6, 4.6)], 0.32, 0.32, "3a2a26", height=0.5), p.line([(3.0, 4.6), (3.0, 5.6)], 0.18, 0.18, "3a2a26", height=0.5)
    p.poly([(-0.2, -0.2), (6.2, -0.2), (6.2, 1.1), (-0.2, 1.1)], "e6dfce", height=0.8)


@face("cow_face", "cow_leg")           # 8 x 8
def _(p):
    p.poly([(2.6, -0.2), (5.4, -0.2), (5.0, 5.2), (3.0, 5.2)], "ede4d4", height=0.3)
    eye(p, 1.2, 3.0), eye(p, 6.8, 3.0)
    p.poly([(1.4, 5.0), (6.6, 5.0), (6.6, 8.2), (1.4, 8.2)], "c79c8a", height=0.6, gloss=0.55, skin=0.4)
    p.oval(2.6, 6.2, 0.55, 0.62, "4a2a24", height=0.5, light=0), p.oval(5.4, 6.2, 0.55, 0.62, "4a2a24", height=0.5, light=0), p.line([(2.6, 7.5), (5.4, 7.5)], 0.2, 0.2, "7c4c40", height=0.5)


@face("boar_face", "boar_hide")        # 8 x 7
def _(p):
    eye(p, 1.6, 2.6, 0.7, 0.7), eye(p, 6.4, 2.6, 0.7, 0.7)
    p.poly([(2.2, 3.8), (5.8, 3.8), (5.8, 6.8), (2.2, 6.8)], "9b7a68", height=0.8, gloss=0.5, skin=0.3)
    p.oval(3.2, 5.0, 0.45, 0.62, "2c1a16", height=0.6, light=0), p.oval(4.8, 5.0, 0.45, 0.62, "2c1a16", height=0.6, light=0)
    p.line([(1.7, 6.6), (1.2, 4.6)], 0.42, 0.25, "efe8d2", height=1.0, gloss=0.5), p.line([(6.3, 6.6), (6.8, 4.6)], 0.42, 0.25, "efe8d2", height=1.0, gloss=0.5)


@face("deer_face", "deer_fur")         # 6 x 6
def _(p):
    eye(p, 0.9, 2.4), eye(p, 5.1, 2.4)
    p.poly([(1.8, 3.4), (4.2, 3.4), (4.2, 6.2), (1.8, 6.2)], "dcc09a", height=0.4)
    p.poly([(2.2, 4.0), (3.8, 4.0), (3.6, 5.2), (2.4, 5.2)], "2a1a14", height=0.6, gloss=0.7)


@face("hare_face", "hare_fur")         # 5 x 5
def _(p):
    eye(p, 0.8, 2.0, 0.7, 0.8), eye(p, 4.2, 2.0, 0.7, 0.8)
    p.oval(2.5, 3.8, 1.4, 1.0, "e9dcc6", height=0.4), p.poly([(2.0, 2.9), (3.0, 2.9), (2.5, 3.7), (2.5, 3.7)], "b0675c", height=0.6)


@face("hen_face", "hen_feathers")      # 4 x 6
def _(p):
    eye(p, 0.6, 2.0, 0.5, 0.55, None), eye(p, 3.4, 2.0, 0.5, 0.55, None)


@face("wolf_face", "wolf_fur")         # 6 x 6
def _(p):
    p.poly([(-0.2, 3.4), (6.2, 3.4), (5.2, 6.2), (0.8, 6.2)], "cfcabc", height=0.3)
    eye(p, 1.1, 2.6, 0.75, 0.6, "f4d98a", "3a2a12"), eye(p, 4.9, 2.6, 0.75, 0.6, "f4d98a", "3a2a12")
    p.poly([(2.2, 3.6), (3.8, 3.6), (3.6, 4.7), (2.4, 4.7)], "17130f", height=0.6, gloss=0.7)


@face("trout_face", "trout_side")      # 2 x 4
def _(p):
    p.oval(1.0, 1.4, 0.6, 0.6, "f0e8c8", height=0.4, light=0), p.oval(1.0, 1.4, 0.34, 0.34, "15120e", height=0.5, light=0)



def _(p):
    p.poly([(-0.2, -0.2), (8.2, -0.2), (8.2, 1.4), (5.4, 2.0), (3.0, 1.3), (-0.2, 2.2)], "221f1c", height=0.6)
    for x in (2.0, 6.0):
        p.oval(x, 3.8, 1.35, 1.0, "1a201a", height=-0.4, light=0), eye(p, x, 3.9, 0.5, 0.42, None, "d9f05a", glow=0.75)
    p.oval(4.0, 5.2, 0.55, 0.5, "26302a", height=-0.3, light=0)
    p.poly([(2.0, 6.2), (6.0, 6.2), (5.6, 7.5), (2.4, 7.5)], "1c1512", height=-0.4)
    for x in (2.6, 3.7, 4.8):
        p.poly([(x, 6.2), (x + 0.6, 6.2), (x + 0.5, 6.9), (x + 0.1, 6.9)], "cfc6a2", height=0.4)



def _(p):
    for x in (2.1, 5.9):
        p.oval(x, 3.7, 1.35, 1.2, "14110f", height=-0.8, light=0), p.oval(x, 3.8, 0.4, 0.4, "7fd8ff", height=-0.6, light=0, glow=0.8)
    p.poly([(3.5, 4.8), (4.5, 4.8), (4.8, 5.8), (3.2, 5.8)], "1c1815", height=-0.6)
    p.line([(1.5, 7.0), (6.5, 7.0)], 0.5, 0.5, "2a241f", height=-0.4)
    for x in (2.2, 3.3, 4.4, 5.5):
        p.line([(x, 6.5), (x, 7.5)], 0.26, 0.26, "e9e3cf", height=0.3)


@face("spider_face", "spider_shell")   # 8 x 7
def _(p):
    for x, y, s in ((2.6, 2.6, 0.85), (5.4, 2.6, 0.85), (1.0, 1.9, 0.5), (7.0, 1.9, 0.5), (2.0, 1.0, 0.42), (6.0, 1.0, 0.42)):
        p.oval(x, y, s, s, "ff3b30", light=0.4, height=0.6, gloss=0.9, glow=0.85)
    for x in (2.8, 5.2):
        p.line([(x, 4.6), (x + (4 - x) * 0.3, 6.6)], 0.62, 0.3, "8d7f8c", height=0.8, gloss=0.7)


@face("player_face", "player_skin")    # 8 x 8
def _(p):
    # fringe (convex pieces only: a band, teeth and sideburns), brows, big clear eyes, a nose with shadow, a mouth
    hair = "46301c"
    p.poly([(-0.2, -0.2), (8.2, -0.2), (8.2, 2.1), (-0.2, 2.1)], hair, height=0.8)
    for x0, x1, depth in ((0.6, 2.0, 2.9), (2.6, 3.9, 2.5), (4.4, 5.7, 2.8), (6.3, 7.6, 2.4)):
        p.poly([(x0, 1.8), (x1, 1.8), (x1 - 0.35, depth), (x0 + 0.35, depth)], hair, height=0.8)
    p.poly([(-0.2, 1.8), (0.95, 1.8), (0.95, 3.7), (-0.2, 3.7)], hair, height=0.8)
    p.poly([(7.05, 1.8), (8.2, 1.8), (8.2, 3.7), (7.05, 3.7)], hair, height=0.8)
    p.line([(1.25, 3.35), (3.05, 3.1)], 0.42, 0.3, "38220f", height=0.4), p.line([(6.75, 3.35), (4.95, 3.1)], 0.42, 0.3, "38220f", height=0.4)
    for x in (2.1, 5.9):
        p.poly([(x - 1.0, 3.55), (x + 1.0, 3.55), (x + 1.0, 5.35), (x - 1.0, 5.35)], "f7f2e8", height=0.2, gloss=0.85)
        p.poly([(x - 0.45, 3.75), (x + 0.45, 3.75), (x + 0.45, 5.15), (x - 0.45, 5.15)], "2e6b4f", height=0.3, gloss=0.95)
        p.poly([(x - 0.25, 4.15), (x + 0.25, 4.15), (x + 0.25, 4.75), (x - 0.25, 4.75)], "140d0c", height=0.35, gloss=0.9)
    p.oval(4.0, 5.5, 0.75, 0.55, "bd8763", height=0.85, light=0.15)
    p.line([(3.6, 5.85), (4.4, 5.85)], 0.24, 0.2, "8a563e", height=0.5)
    p.line([(2.9, 6.9), (5.1, 6.9)], 0.38, 0.34, "8a4f3d", height=0.3)
    p.poly([(0.9, 5.4), (2.2, 5.4), (2.2, 6.2), (0.9, 6.2)], "d9a684", height=0.35), p.poly([(5.8, 5.4), (7.1, 5.4), (7.1, 6.2), (5.8, 6.2)], "d9a684", height=0.35)


def armour(name, tones, gloss=0.5, seed=0):
    """riveted plate steel: panels with dark seams, scratches and worn edges"""
    NAMES.add(name)

    def make(n):
        s = seed_of(n) + seed
        c = cells(4, seed=s, jitter=0.25)
        panel = 0.82 + 0.36 * c.value(4)
        edge = smooth(0.0, 0.10, c.edge)
        f = fbm(6, octaves=3, seed=s + 2)
        t = 0.5 + 0.3 * f + 0.06 * grain(s)
        col = ramp(t, *tones) * panel[..., None] * (0.45 + 0.55 * edge)[..., None]
        col *= (0.9 + 0.2 * noise(28, seed=s + 3))[..., None]
        return Material(col, 0.35 * edge - 0.2, gloss, metal=1.0, metal_kind="iron", porous=0.25, skin=0)
    TEXTURES[name] = make


armour("robot_armour", ("3c4046", "565b63", "767c85", "9aa0a8"))
armour("robot_frame", ("2b2e33", "3f434a", "585e66", "767d87"), gloss=0.4, seed=7)
hide("robot_joint", ("1d1f23", "2e3238", "454b52", "5f666f"), gloss=0.55, skin=0)


def _lamp(name, tone):
    NAMES.add(name)
    def make(n):
        return Material(np.ones((S, S, 3)) * np.array([int(tone[i:i + 2], 16) for i in (0, 2, 4)]) / 255.0,
                        np.full((S, S), 0.3), 0.3, glow=1.0, porous=0.1, skin=0)
    TEXTURES[name] = make


_lamp("robot_lamp", "ffb43a")
_lamp("robot_eye_red", "ff4030")


@face("walker_face", "robot_armour")      # 8 x 7
def _(p):
    p.poly([(-0.2, 1.2), (8.2, 1.2), (8.2, 4.2), (-0.2, 4.2)], "0c0d10", height=0.5, gloss=0.85)
    for x in (2.2, 5.8):
        p.oval(x, 2.7, 1.05, 0.62, "ffb43a", height=0.7, light=0, gloss=0.9, glow=0.95)
    for x in (2.8, 3.8, 4.8):
        p.line([(x, 5.2), (x, 6.8)], 0.38, 0.38, "14161a", height=0.2)
    p.line([(1.4, 4.9), (6.6, 4.9)], 0.3, 0.3, "23262b", height=0.3)
    for x, y in ((0.6, 0.6), (7.4, 0.6), (0.6, 6.4), (7.4, 6.4)):
        p.oval(x, y, 0.3, 0.3, "a8aeb6", height=0.9, light=0)


@face("shooter_face", "robot_frame")      # 7 x 7
def _(p):
    p.poly([(-0.2, 1.6), (7.2, 1.6), (7.2, 4.6), (-0.2, 4.6)], "0c0d10", height=0.5, gloss=0.85)
    p.oval(3.5, 3.1, 1.5, 1.05, "ff4030", height=0.7, light=0, gloss=0.9, glow=0.95)
    p.oval(3.5, 3.1, 0.55, 0.42, "ffd9c9", height=0.9, light=0, glow=1.0)
    for x in (0.9, 6.1):
        p.oval(x, 4.0, 0.5, 0.38, "ff9040", height=0.6, light=0, glow=0.8)
    for x in (2.4, 3.5, 4.6):
        p.line([(x, 5.4), (x, 6.6)], 0.34, 0.34, "14161a", height=0.2)


@face("walker_chest", "robot_armour")     # 10 x 9 front plate
def _(p):
    p.oval(5.0, 3.4, 2.1, 2.1, "14161a", height=0.5, light=0)
    p.oval(5.0, 3.4, 1.35, 1.35, "ffb43a", height=0.8, light=0, gloss=0.9, glow=0.95)
    for y in (6.6, 7.6):
        p.line([(1.6, y), (8.4, y)], 0.42, 0.42, "1c1f24", height=0.2)
    for x, y in ((0.9, 0.9), (9.1, 0.9), (0.9, 8.1), (9.1, 8.1)):
        p.oval(x, y, 0.34, 0.34, "a8aeb6", height=0.9, light=0)


@face("shooter_chest", "robot_frame")     # 8 x 9 front plate
def _(p):
    for y in (2.0, 3.1, 4.2):
        p.line([(1.2, y), (6.8, y)], 0.5, 0.5, "14161a", height=0.2)
    p.oval(4.0, 6.8, 1.15, 0.8, "ff4030", height=0.7, light=0, glow=0.9)


def wisp(n):
    c = cells(4, seed=6, jitter=0.9)
    a = c.value(7) * 6.28
    f = np.cos(a) * c.dx + np.sin(a) * c.dy
    t = 0.55 + 0.45 * f + 0.2 * (c.value(8) - 0.5)
    return Material(ramp(t, "1f6fa8", "56c4f0", "b8f0ff", "ffffff"), 0.8 * f, 0.92, skin=0.8, glow=0.55 + 0.4 * np.clip(t, 0, 1), shade=0.1)


NAMES.add("wisp_core")
TEXTURES["wisp_core"] = wisp
