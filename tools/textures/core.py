"""Sculpting kit for the block textures.

A material is modelled at 128 x 128 as a height field with colour, gloss, reflectance and glow, and reduced to 16 x 16
at the end. The normal and specular maps come from the same surface as the colour, so all three always agree.

Files follow the labPBR 1.3 convention:
  name.png     colour, alpha = opacity (for tinted opaque blocks: how much of the biome colour a texel takes)
  name_n.png   normal x, normal y (down), ambient occlusion, height
  name_s.png   smoothness, reflectance (>= 230: metals), porosity / subsurface, glow (255 = none)
"""
import zlib
from dataclasses import dataclass, field

import numpy as np

T = 16            # texels per side of the finished texture
K = 8             # working pixels per texel
S = T * K

Y, X = np.meshgrid((np.arange(S) + 0.5) / S, (np.arange(S) + 0.5) / S, indexing="ij")

METAL = {"iron": 230, "gold": 231, "aluminium": 232, "chrome": 233, "copper": 234, "lead": 235, "platinum": 236, "silver": 237, "own": 255}


def seed_of(name):
    return zlib.crc32(name.encode())


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    a, b = np.asarray(a, float), np.asarray(b, float)
    t = np.asarray(t, float)
    if t.ndim == 2 and (a.ndim in (1, 3) or b.ndim in (1, 3)):
        t = t[..., None]
    return a + (b - a) * t


def rgb(h):
    """'8a7f6b' -> three floats, still in display (sRGB) space"""
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)]) / 255.0


def ramp(t, *stops):
    """colour gradient through hex colours, evenly spaced"""
    cols = np.array([rgb(s) for s in stops])
    t = np.clip(t, 0, 1) * (len(stops) - 1)
    i = np.clip(t.astype(int), 0, len(stops) - 2)
    f = (t - i)[..., None]
    return cols[i] * (1 - f) + cols[i + 1] * f


# --- noise that tiles -------------------------------------------------------------------------------------------------
def noise(fx, fy=None, seed=0, x=None, y=None):
    """gradient noise with whole periods, about -1 .. 1"""
    fy = fx if fy is None else fy
    x = X if x is None else x
    y = Y if y is None else y
    r = np.random.default_rng(seed & 0xFFFFFFFF)
    a = r.random((fy, fx)) * 2 * np.pi
    gx, gy = np.cos(a), np.sin(a)
    u, v = x * fx, y * fy
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - i, v - j
    su, sv = fu * fu * fu * (fu * (fu * 6 - 15) + 10), fv * fv * fv * (fv * (fv * 6 - 15) + 10)

    def g(di, dj):
        jj, ii = (j + dj) % fy, (i + di) % fx
        return gx[jj, ii] * (fu - di) + gy[jj, ii] * (fv - dj)
    return ((g(0, 0) * (1 - su) + g(1, 0) * su) * (1 - sv) + (g(0, 1) * (1 - su) + g(1, 1) * su) * sv) * 1.5


def fbm(fx, fy=None, octaves=4, seed=0, gain=0.55, x=None, y=None):
    fy = fx if fy is None else fy
    out, amp, total = 0, 1.0, 0.0
    for o in range(octaves):
        if max(fx, fy) << o > 64:
            break
        out = out + amp * noise(fx << o, fy << o, seed + o * 101, x, y)
        total += amp
        amp *= gain
    return out / total


def ridged(fx, fy=None, octaves=3, seed=0, gain=0.55, x=None, y=None):
    fy = fx if fy is None else fy
    out, amp, total = 0, 1.0, 0.0
    for o in range(octaves):
        out = out + amp * (1 - np.abs(noise(fx << o, fy << o, seed + o * 91, x, y)))
        total += amp
        amp *= gain
    return out / total


def grain(seed, amount=1.0):
    """independent value per finished texel"""
    r = np.random.default_rng(seed & 0xFFFFFFFF)
    return np.kron(r.random((T, T)) * 2 - 1, np.ones((K, K))) * amount


@dataclass
class Cells:
    d1: np.ndarray      # distance to the nearest centre
    d2: np.ndarray      # and to the second nearest
    id: np.ndarray      # number of the nearest centre
    dx: np.ndarray      # offset from the centre
    dy: np.ndarray
    n: int

    @property
    def edge(self):
        return self.d2 - self.d1

    def value(self, seed):
        """a random number per cell"""
        return np.random.default_rng(seed & 0xFFFFFFFF).random(self.n)[self.id]


def cells(nx, ny=None, seed=0, jitter=0.85, stretch=1.0, points=None, x=None, y=None):
    """Voronoi cells, distances in units of 1 / nx; stretch > 1 makes them wider than tall"""
    ny = nx if ny is None else ny
    x = X if x is None else x
    y = Y if y is None else y
    r = np.random.default_rng(seed & 0xFFFFFFFF)
    if points is None:
        gx, gy = np.meshgrid(np.arange(nx), np.arange(ny))
        px = (gx + 0.5 + (r.random(gx.shape) - 0.5) * jitter + 0.5 * (gy % 2)) / nx
        py = (gy + 0.5 + (r.random(gx.shape) - 0.5) * jitter) / ny
        points = np.stack([px.ravel() % 1, py.ravel() % 1], 1)
    best = np.full(X.shape, 9.0)
    second = np.full(X.shape, 9.0)
    ident = np.zeros(X.shape, int)
    bx, by = np.zeros(X.shape), np.zeros(X.shape)
    for k, (cx, cy) in enumerate(points):
        dx = (x - cx + 0.5) % 1 - 0.5
        dy = (y - cy + 0.5) % 1 - 0.5
        d = np.hypot(dx * nx / stretch, dy * nx * (ny / nx) ** 0)
        closer = d < best
        second = np.where(closer, best, np.minimum(second, d))
        bx, by = np.where(closer, dx * nx, bx), np.where(closer, dy * nx, by)
        ident = np.where(closer, k, ident)
        best = np.where(closer, d, best)
    return Cells(best, second, ident, bx, by, len(points))


def blur(a, sigma):
    """periodic Gaussian, sigma in working pixels"""
    f, k = np.fft.fftfreq(a.shape[0]), np.fft.fftfreq(a.shape[1])
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (f[:, None] ** 2 + k[None, :] ** 2))
    if a.ndim == 3:
        return np.stack([blur(a[..., c], sigma) for c in range(a.shape[2])], 2)
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))


def reduce(a):
    if a.ndim == 3:
        return a.reshape(T, K, T, K, a.shape[2]).mean((1, 3))
    return a.reshape(T, K, T, K).mean((1, 3))


# --- the finished article ---------------------------------------------------------------------------------------------
@dataclass
class Material:
    """height in texels; colour in display space; the rest 0 .. 1 unless noted"""
    color: np.ndarray
    height: np.ndarray = field(default_factory=lambda: np.zeros((S, S)))
    gloss: object = 0.15              # perceptual smoothness
    f0: object = 0.04                 # reflectance, or a key of METAL
    metal: object = None              # mask 0 .. 1 where `metal_kind` applies
    metal_kind: str = "iron"
    porous: object = 0.3              # soaks up water, 0 .. 1
    skin: object = 0.0                # lets light through, 0 .. 1 (wins over porous)
    glow: object = 0.0
    alpha: object = 1.0
    sprite: bool = False              # cut out: hard edge
    tiles: bool = False               # a cut-out that repeats (leaves)
    layered: bool = False             # top and bottom do not meet: a side with something growing on top
    cut: float = 0.42                 # how much of a texel must be covered to show
    depth: float = 1.0                # exaggeration of the relief
    crisp: float = 0.55               # sharpening after the reduction
    shade: float = 0.5                # how much of the relief is painted into the colour


def field_of(v):
    return np.broadcast_to(np.asarray(v, float), (S, S)).copy()


def shifted(a, by, stops):
    """moved by one row; what leaves on one side comes back on the other, unless it `stops` at the edge"""
    out = np.roll(a, by, 0)
    if stops:
        edge = 0 if by > 0 else -1
        if by:
            out[edge] = a[edge]
    return out


def bake(m: Material):
    """-> colour, normal, specular as 16 x 16 x 4 arrays of bytes"""
    alpha = field_of(m.alpha)
    h = field_of(m.height)
    if m.sprite:
        h = h * alpha
    # relief
    if m.sprite and not m.tiles:
        gx = np.gradient(h, axis=1) * K
        gy = np.gradient(h, axis=0) * K
        around = blur(h, 5)
    else:
        gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * K
        gy = (shifted(h, -1, m.layered) - shifted(h, 1, m.layered)) * 0.5 * K
        around = blur(np.pad(h, ((S // 2, S // 2), (0, 0)), "edge"), 6)[S // 2:-(S // 2)] if m.layered else blur(h, 6)
    limit = 1.6
    gx, gy = np.clip(gx, -limit, limit), np.clip(gy, -limit, limit)
    nx, ny = reduce(-gx) * m.depth, reduce(-gy) * m.depth
    nz = np.ones_like(nx)
    length = np.sqrt(nx * nx + ny * ny + nz)
    normal = np.stack([nx / length, ny / length], 2)
    ao = reduce(np.clip(1 - 0.75 * np.maximum(around - h, 0) * m.depth, 0.25, 1))

    # colour: dark in the hollows, a touch lighter on edges that face up and left
    color = np.broadcast_to(m.color, (S, S, 3)).astype(float)
    lit = 1 + m.shade * (np.clip(h - around, -0.6, 0.6) * 0.55 - 0.10 * np.clip(gx + gy, -1, 1))
    color = np.clip(color * lit[..., None], 0, 1)
    if m.sprite:
        weight = reduce(alpha)
        c = reduce(color * alpha[..., None]) / np.maximum(weight, 1e-4)[..., None]
        a = (weight > m.cut).astype(float)
        c = bleed(c, a)
    else:
        c = reduce(color)
        a = reduce(alpha)
        soft = sum(np.roll(shifted(c, dy, m.layered), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1)) / 9
        c = np.clip(c + (c - soft) * m.crisp, 0, 1)

    low, high = h.min(), h.max()
    relief = reduce((h - low) / (high - low)) if high - low > 1e-3 else np.ones((T, T))
    out_n = np.dstack([normal * 0.5 + 0.5, ao, 0.02 + 0.98 * relief])

    gloss = np.clip(reduce(field_of(m.gloss)), 0, 1)
    f0 = np.clip(reduce(field_of(m.f0)), 0, 0.89)
    refl = np.round(f0 * 255)
    if m.metal is not None:
        refl = np.where(reduce(field_of(m.metal)) > 0.5, METAL[m.metal_kind], refl)
    skin = reduce(field_of(m.skin))
    porous = np.round(np.clip(reduce(field_of(m.porous)), 0, 1) * 64)
    third = np.where(skin > 0.02, 65 + np.round(np.clip(skin, 0, 1) * 190), porous)
    glow = np.clip(reduce(field_of(m.glow)), 0, 1)
    fourth = np.where(glow > 0.004, np.round(glow * 254), 255)
    out_s = np.dstack([np.round(gloss * 255), refl, third, fourth]).astype(np.uint8)
    out_c = np.dstack([c, a])
    return (np.round(out_c * 255).astype(np.uint8), np.round(np.clip(out_n, 0, 1) * 255).astype(np.uint8), out_s)


def bleed(c, a):
    """paints the invisible texels like their neighbours, so that distant (averaged) versions have no dark fringe"""
    c = c.copy()
    known = a > 0
    while known.any() and not known.all():
        total, weight = np.zeros_like(c), np.zeros((T, T))
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                k = np.roll(np.roll(known, dy, 0), dx, 1)
                total += np.roll(np.roll(c * known[..., None], dy, 0), dx, 1)
                weight += k
        new = ~known & (weight > 0)
        c[new] = total[new] / weight[new][:, None]
        known = known | new
    return c


# --- drawing shapes: plants, tools, food ------------------------------------------------------------------------------
def strokes(lines, wrap=False, x=None, y=None):
    """distance in texels to a set of lines ((x0, y0, x1, y1), ...); with wrap they go on across the edges"""
    x, y = X * T if x is None else x, Y * T if y is None else y
    best = np.full((S, S), 99.0)
    for x0, y0, x1, y1 in lines:
        for ox in ((-T, 0, T) if wrap else (0,)):
            for oy in ((-T, 0, T) if wrap else (0,)):
                dx, dy, px, py = x1 - x0, y1 - y0, x - x0 - ox, y - y0 - oy
                k = np.clip((px * dx + py * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
                best = np.minimum(best, np.hypot(px - k * dx, py - k * dy))
    return best


class Paint:
    """Shapes on a transparent sheet. Coordinates in texels, (0, 0) top left, (16, 16) bottom right.
    With wrap, shapes that leave on one side come back on the other, so the sheet tiles."""

    def __init__(self, seed=0, wrap=False):
        self.x, self.y = X * T, Y * T
        self.wrap = wrap
        self.color = np.zeros((S, S, 3))
        self.alpha = np.zeros((S, S))
        self.height = np.zeros((S, S))
        self.gloss = np.full((S, S), 0.2)
        self.metal = np.zeros((S, S))
        self.glow = np.zeros((S, S))
        self.skin = np.zeros((S, S))
        self.f0 = np.full((S, S), 0.04)
        self.rng = np.random.default_rng(seed & 0xFFFFFFFF)
        self.level = 0.0

    def off(self, cx, cy):
        """distance from a point, per axis"""
        dx, dy = self.x - cx, self.y - cy
        if self.wrap:
            dx, dy = (dx + T / 2) % T - T / 2, (dy + T / 2) % T - T / 2
        return dx, dy

    def put(self, inside, color, height=0.0, gloss=0.2, metal=0.0, glow=0.0, skin=0.0, f0=0.04):
        """inside: 0 .. 1 coverage"""
        inside = np.clip(inside, 0, 1)
        self.level += 0.02
        for name, v in (("height", height + self.level), ("gloss", gloss), ("metal", metal), ("glow", glow), ("skin", skin), ("f0", f0)):
            a = getattr(self, name)
            a += (v - a) * inside
        color = np.asarray(color, float)
        self.color += (color - self.color) * inside[..., None]
        self.alpha = np.maximum(self.alpha, inside)
        return self

    def line(self, pts, w0, w1, c0, c1=None, bulge=0.35, height=0.0, **kw):
        """a tapering, rounded stroke through the points"""
        pts = np.asarray(pts, float)
        c0 = rgb(c0) if isinstance(c0, str) else np.asarray(c0, float)
        c1 = c0 if c1 is None else (rgb(c1) if isinstance(c1, str) else np.asarray(c1, float))
        seg = np.hypot(*(pts[1:] - pts[:-1]).T)
        total = max(seg.sum(), 1e-6)
        best = np.full((S, S), 1e9)
        where = np.zeros((S, S))
        done = 0.0
        for a, b, l in zip(pts[:-1], pts[1:], seg):
            d = b - a
            ux, uy = self.off(*((a + b) / 2))
            t = np.clip((ux * d[0] + uy * d[1]) / max(l * l, 1e-9) + 0.5, 0, 1)
            dist = np.hypot(ux - d[0] * (t - 0.5), uy - d[1] * (t - 0.5))
            closer = dist < best
            where = np.where(closer, (done + t * l) / total, where)
            best = np.minimum(best, dist)
            done += l
        r = w0 + (w1 - w0) * where
        inside = np.clip((r - best) * K / 1.5 + 0.5, 0, 1)
        round_ = np.sqrt(np.clip(1 - (best / np.maximum(r, 1e-3)) ** 2, 0, 1)) * bulge * np.minimum(r, 2)
        return self.put(inside, c0 + (c1 - c0) * where[..., None], round_ + height, **kw)

    def curve(self, a, b, c, w0, w1, c0, c1=None, n=10, **kw):
        a, b, c = (np.asarray(p, float) for p in (a, b, c))
        t = np.linspace(0, 1, n)[:, None]
        return self.line(a * (1 - t) ** 2 + b * 2 * t * (1 - t) + c * t * t, w0, w1, c0, c1, **kw)

    def oval(self, cx, cy, rx, ry, color, angle=0.0, light=0.25, bulge=0.6, height=0.0, **kw):
        """a shaded ellipsoid"""
        color = rgb(color) if isinstance(color, str) else np.asarray(color, float)
        ca, sa = np.cos(angle), np.sin(angle)
        dx, dy = self.off(cx, cy)
        u, v = (dx * ca + dy * sa) / rx, (-dx * sa + dy * ca) / ry
        r = np.hypot(u, v)
        inside = np.clip((1 - r) * min(rx, ry) * K / 1.5 + 0.5, 0, 1)
        dome = np.sqrt(np.clip(1 - r * r, 0, 1))
        shade = 1 + light * (-(dx / rx + dy / ry) * 0.6)
        return self.put(inside, np.clip(color * shade[..., None], 0, 1), dome * bulge * min(rx, ry) + height, **kw)

    def poly(self, pts, color, light=0.0, bulge=0.0, soft=1.5, height=0.0, **kw):
        """a convex polygon, corners clockwise"""
        color = rgb(color) if isinstance(color, str) else np.asarray(color, float)
        pts = np.asarray(pts, float)
        dist = np.full((S, S), 1e9)
        m = pts.mean(0)
        ux, uy = self.off(*m)
        for a, b in zip(pts - m, np.roll(pts, -1, 0) - m):
            d = b - a
            l = np.hypot(*d)
            if l > 1e-6:
                dist = np.minimum(dist, ((uy - a[1]) * d[0] - (ux - a[0]) * d[1]) / l)
        inside = np.clip(dist * K / soft + 0.5, 0, 1)
        shade = 1 - light * (ux + uy) / 8
        return self.put(inside, np.clip(color * shade[..., None], 0, 1), np.clip(dist, 0, 1.5) * bulge + height, **kw)

    def erase(self, inside):
        self.alpha = self.alpha * (1 - np.clip(inside, 0, 1))
        return self

    def speckle(self, amount, seed=1):
        self.color = np.clip(self.color * (1 + grain(seed, amount))[..., None], 0, 1)
        return self

    def leaf(self, x, y, angle, length, width, color, tip=None, vein=0.0, **kw):
        """a pointed leaf starting at (x, y); angle 0 points right, -pi/2 up"""
        color = rgb(color) if isinstance(color, str) else np.asarray(color, float)
        tip = color if tip is None else (rgb(tip) if isinstance(tip, str) else np.asarray(tip, float))
        ca, sa = np.cos(angle), np.sin(angle)
        ux, uy = self.off(x + ca * length / 2, y + sa * length / 2)
        t = (ux * ca + uy * sa) / length + 0.5
        side = -ux * sa + uy * ca
        w = width * np.sin(np.pi * np.clip(t, 0, 1) ** 0.75) + 1e-3
        inside = np.clip((w - np.abs(side)) * K / 1.4 + 0.5, 0, 1) * (t > 0) * (t < 1)
        c = color + (tip - color) * np.clip(t, 0, 1)[..., None]
        c = c * (1 + 0.16 * np.sign(-side))[..., None] * (1 - vein * smooth(0.28, 0.0, np.abs(side)))[..., None]
        kw.setdefault("height", 0.0)
        kw["height"] = kw["height"] + 0.35 * (1 - np.abs(side) / w)
        return self.put(inside, np.clip(c, 0, 1), **kw)

    def material(self, **kw):
        kw.setdefault("shade", 0.35)
        kw.setdefault("sprite", True)
        return Material(self.color, self.height, self.gloss, self.f0, self.metal, alpha=self.alpha, glow=self.glow, skin=self.skin, **kw)


# --- registry ---------------------------------------------------------------------------------------------------------
TEXTURES = {}


def texture(*names):
    """decorator: the function returns the Material for the given texture name"""
    def register(fn):
        for n in names:
            TEXTURES[n] = fn
        return fn
    return register


def define(name, fn):
    TEXTURES[name] = lambda _name, fn=fn: fn()
