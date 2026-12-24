#include "worldgen/trees.h"

#include <cstdlib>

#include "core/math.h"
#include "core/random.h"

namespace bc {
namespace {

struct Grower {
    Canvas& c;
    Rng rng;
    uint32_t seed;

    float noiseAt(int x, int y, int z) const { return hashFloat(hash3(x, y, z, seed)); }

    void trunk(int x, int y, int z, int height, BlockState log) { for (int i = 0; i < height; ++i) c.wood(x, y + i, z, log); }

    // A limb of logs from a to b, turned the way it runs.
    void limb(Vec3 a, Vec3 b, BlockState log) {
        const Vec3 d = b - a;
        const float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
        const int axis = ay >= ax && ay >= az ? 0 : ax >= az ? 1 : 2;
        const int n = std::max(1, ifloor(std::max({ax, ay, az}) + 0.5f));
        for (int i = 0; i <= n; ++i) {
            const Vec3 p = a + d * (float(i) / float(n));
            c.wood(ifloor(p.x + 0.5f), ifloor(p.y + 0.5f), ifloor(p.z + 0.5f), withAxis(log, axis));
        }
    }

    // An ellipsoid of leaves with a ragged edge.
    void foliage(Vec3 m, float rx, float ry, float rz, BlockState leaves, float ragged = 0.35f) {
        const int x0 = ifloor(m.x - rx), x1 = ifloor(m.x + rx + 1), y0 = ifloor(m.y - ry), y1 = ifloor(m.y + ry + 1), z0 = ifloor(m.z - rz), z1 = ifloor(m.z + rz + 1);
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const Vec3 d{(float(x) - m.x) / rx, (float(y) - m.y) / ry, (float(z) - m.z) / rz};
                    const float r = dot(d, d);
                    if (r < 1.f - ragged * noiseAt(x, y, z)) c.soft(x, y, z, leaves);
                }
    }
    // A flat, roughly round layer.
    void layer(int x, int y, int z, float r, BlockState leaves, float ragged = 0.25f) {
        const int n = ifloor(r + 1);
        for (int dz = -n; dz <= n; ++dz)
            for (int dx = -n; dx <= n; ++dx)
                if (std::sqrt(float(dx * dx + dz * dz)) < r + 0.35f - ragged * 2.f * noiseAt(x + dx, y, z + dz)) c.soft(x + dx, y, z + dz, leaves);
    }
    // Strands hanging from the underside of a canopy.
    void curtain(int x, int y, int z, float r, int longest, float density, BlockState what) {
        const int n = ifloor(r + 1);
        for (int dz = -n; dz <= n; ++dz)
            for (int dx = -n; dx <= n; ++dx) {
                const float d = std::sqrt(float(dx * dx + dz * dz));
                if (d > r + 0.4f || d < r * 0.55f || noiseAt(x + dx, y + 77, z + dz) > density) continue;
                const int len = 1 + int(noiseAt(x + dx, y + 78, z + dz) * float(longest));
                for (int k = 0; k < len; ++k) c.soft(x + dx, y - k, z + dz, what);
            }
    }
    Vec3 around(float angle, float r, float y) const { return {std::cos(angle) * r, y, std::sin(angle) * r}; }
};

void oak(Grower& g, Vec3 b, Wood w, float size) {
    const auto& s = B.wood[w];
    const int h = g.rng.range(4, 6) + ifloor(size * 2.f);
    g.trunk(int(b.x), int(b.y) + 1, int(b.z), h, s.log);
    const Vec3 top = b + Vec3{0, float(h), 0};
    const int limbs = g.rng.range(2, 4);
    const float turn = g.rng.range(0.f, kTau);
    for (int i = 0; i < limbs; ++i) {
        const float a = turn + float(i) * kTau / float(limbs) + g.rng.range(-0.4f, 0.4f), r = g.rng.range(1.6f, 2.4f) * size;
        const Vec3 from = top - Vec3{0, g.rng.range(0.f, 1.6f), 0}, to = from + g.around(a, r, g.rng.range(0.6f, 1.8f));
        g.limb(from, to, s.log);
        g.foliage(to + Vec3{0, 0.5f, 0}, 2.2f * size, 1.7f * size, 2.2f * size, s.leaves);
    }
    g.foliage(top + Vec3{0, 1.6f, 0}, 2.6f * size, 2.1f * size, 2.6f * size, s.leaves);
}

void bigOak(Grower& g, Vec3 b) {
    const auto& s = B.wood[Oak];
    const int x = int(b.x), y = int(b.y), z = int(b.z), h = g.rng.range(8, 12);
    for (int i = 0; i < 4; ++i) g.trunk(x + (i & 1), y + 1, z + (i >> 1), h - (i ? g.rng.range(0, 2) : 0), s.log);
    for (int i = 0; i < 6; ++i) {   // buttresses
        const float a = float(i) * kTau / 6.f + g.rng.range(-0.3f, 0.3f);
        const Vec3 r = g.around(a, 1.9f, 0);
        g.c.wood(ifloor(b.x + 0.5f + r.x + 0.5f), y + 1, ifloor(b.z + 0.5f + r.z + 0.5f), s.log);
    }
    const Vec3 mid{b.x + 0.5f, b.y, b.z + 0.5f};
    const int limbs = g.rng.range(6, 8);
    for (int i = 0; i < limbs; ++i) {
        const float a = float(i) * 2.399f + g.rng.range(-0.3f, 0.3f), up = float(h) * g.rng.range(0.45f, 0.95f), len = g.rng.range(3.6f, 6.0f);
        const Vec3 from = mid + Vec3{0, up, 0}, to = from + g.around(a, len, len * g.rng.range(0.25f, 0.6f));
        g.limb(from, to, s.log);
        g.foliage(to + Vec3{0, 0.4f, 0}, 2.9f, 2.0f, 2.9f, s.leaves);
    }
    g.foliage(mid + Vec3{0, float(h) + 1.8f, 0}, 3.7f, 2.6f, 3.7f, s.leaves);
}

void birch(Grower& g, Vec3 b) {
    const auto& s = B.wood[Birch];
    const int h = g.rng.range(8, 13), x = int(b.x), y = int(b.y), z = int(b.z);
    g.trunk(x, y + 1, z, h, s.log);
    g.foliage(b + Vec3{0, float(h) * 0.78f + 1.f, 0}, 2.1f, float(h) * 0.34f, 2.1f, s.leaves, 0.45f);
    g.c.soft(x, y + h + 1, z, s.leaves);
    g.c.soft(x, y + h + 2, z, s.leaves);
}

void spruce(Grower& g, Vec3 b, bool tall) {
    const auto& s = B.wood[Spruce];
    const int h = tall ? g.rng.range(17, 27) : g.rng.range(8, 13), x = int(b.x), y = int(b.y), z = int(b.z);
    g.trunk(x, y + 1, z, h, s.log);
    const int bare = tall ? h / 4 + g.rng.range(0, 3) : g.rng.range(1, 2);
    const float widest = tall ? 3.6f : 2.9f;
    int whorl = 0;
    for (int i = h; i > bare; --i, ++whorl) {   // whorls of branches, each hanging over the next
        const float down = float(h - i) / float(h - bare);
        const float r = 0.5f + widest * std::pow(down, 0.8f) - (whorl % 3 == 0 ? 0.9f : whorl % 3 == 1 ? 0.f : 0.45f);
        if (r > 0.4f) g.layer(x, y + i, z, r, s.leaves, 0.22f);
    }
    g.c.soft(x, y + h + 1, z, s.leaves);
    g.c.soft(x, y + h + 2, z, s.leaves);
}

void redwood(Grower& g, Vec3 b) {
    const auto& s = B.wood[Redwood];
    const int h = g.rng.range(34, 54), x = int(b.x), y = int(b.y), z = int(b.z);
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const int d = dx * dx + dz * dz;
            if (d > 5) continue;
            // a fluted foot, a plus above it, one log at the tip
            const int reach = d == 0 ? h : d == 1 ? h * 3 / 5 : d == 2 ? h * 2 / 5 : g.rng.range(1, 4);
            for (int i = -2; i < reach; ++i) g.c.wood(x + dx, y + 1 + i, z + dz, s.log);
        }
    // Whorls of drooping branches with open air between them, not a solid cone of needles.
    const int bare = h * 2 / 5 + g.rng.range(-3, 4);
    const float turn = g.rng.range(0.f, kTau);
    for (int i = h; i > bare; i -= g.rng.range(3, 5)) {
        const float down = float(h - i) / float(std::max(h - bare, 1));
        const float r = 1.6f + 5.2f * std::pow(down, 0.75f);
        const Vec3 c{float(x), float(y + i), float(z)};
        const int limbs = 4 + g.rng.range(0, 2);
        for (int k = 0; k < limbs; ++k) {
            const float a = turn + float(i) * 0.7f + float(k) * kTau / float(limbs) + g.rng.range(-0.25f, 0.25f);
            const Vec3 to = c + g.around(a, r * g.rng.range(0.62f, 0.85f), -r * 0.14f);
            g.limb(c, to, s.log);
            g.foliage(to + Vec3{0, 0.7f, 0}, r * 0.4f, 1.05f, r * 0.4f, s.leaves, 0.45f);
        }
        g.layer(x, y + i + 1, z, r * 0.66f, s.leaves, 0.5f);
        g.layer(x, y + i, z, r * 0.8f, s.leaves, 0.55f);
    }
    g.foliage({float(x), float(y + h + 1), float(z)}, 2.4f, 2.0f, 2.4f, s.leaves, 0.4f);
    g.c.soft(x, y + h + 3, z, s.leaves);
}

void mahogany(Grower& g, Vec3 b) {
    const auto& s = B.wood[Mahogany];
    const int h = g.rng.range(21, 34), x = int(b.x), y = int(b.y), z = int(b.z);
    for (int i = 0; i < 4; ++i) g.trunk(x + (i & 1), y - 1, z + (i >> 1), h, s.log);
    for (int i = 0; i < 7; ++i) {   // plank roots running down from the trunk
        const float a = float(i) * kTau / 7.f + g.rng.range(-0.25f, 0.25f), len = g.rng.range(2.6f, 4.6f);
        g.limb(b + Vec3{0.5f, g.rng.range(3.f, 5.5f), 0.5f}, b + Vec3{0.5f, 0.f, 0.5f} + g.around(a, len, -1.f), s.log);
    }
    const Vec3 mid{b.x + 0.5f, b.y, b.z + 0.5f};
    for (int i = 0; i < 5; ++i) {
        const float a = float(i) * 2.399f + g.rng.range(-0.3f, 0.3f), up = float(h) - g.rng.range(0.f, 7.f), len = g.rng.range(3.5f, 6.5f);
        const Vec3 from = mid + Vec3{0, up - 3.f, 0}, to = from + g.around(a, len, 3.f);
        g.limb(from, to, s.log);
        const float r = g.rng.range(3.1f, 4.6f);
        g.foliage(to + Vec3{0, 0.8f, 0}, r, 1.7f, r, s.leaves);
        g.curtain(ifloor(to.x), ifloor(to.y) - 1, ifloor(to.z), r - 0.8f, 9, 0.16f, BlockState(B.vine + g.rng.range(0, 3)));
    }
    g.foliage(mid + Vec3{0, float(h) + 0.8f, 0}, 5.2f, 2.3f, 5.2f, s.leaves);
}

void acacia(Grower& g, Vec3 b) {
    const auto& s = B.wood[Acacia];
    const float a = g.rng.range(0.f, kTau);
    const float h = float(g.rng.range(4, 6));
    const Vec3 knee = b + Vec3{0, h * 0.55f, 0}, tip = knee + g.around(a, g.rng.range(1.5f, 2.6f), h * 0.6f);
    g.limb(b + Vec3{0, 1, 0}, knee, s.log);
    g.limb(knee, tip, s.log);
    auto umbrella = [&](Vec3 p, float r) {
        g.layer(ifloor(p.x + 0.5f), ifloor(p.y + 0.5f) + 1, ifloor(p.z + 0.5f), r, s.leaves);
        g.layer(ifloor(p.x + 0.5f), ifloor(p.y + 0.5f) + 2, ifloor(p.z + 0.5f), r * 0.55f, s.leaves);
    };
    umbrella(tip, g.rng.range(3.0f, 4.0f));
    if (g.rng.chance(0.75f)) {
        const Vec3 second = knee + g.around(a + kPi + g.rng.range(-0.7f, 0.7f), g.rng.range(1.6f, 2.8f), h * 0.3f);
        g.limb(knee, second, s.log);
        umbrella(second, g.rng.range(2.2f, 3.0f));
    }
}

void cherry(Grower& g, Vec3 b) {
    const auto& s = B.wood[Cherry];
    const int h = g.rng.range(3, 5);
    g.trunk(int(b.x), int(b.y) + 1, int(b.z), h, s.log);
    const Vec3 fork = b + Vec3{0, float(h), 0};
    const int limbs = g.rng.range(3, 4);
    const float turn = g.rng.range(0.f, kTau);
    for (int i = 0; i < limbs; ++i) {
        const float a = turn + float(i) * kTau / float(limbs) + g.rng.range(-0.3f, 0.3f);
        const Vec3 to = fork + g.around(a, g.rng.range(2.4f, 3.8f), g.rng.range(1.6f, 3.2f));
        g.limb(fork, to, s.log);
        const float r = g.rng.range(2.7f, 3.5f);
        g.foliage(to + Vec3{0, 0.6f, 0}, r, 1.7f, r, s.leaves, 0.3f);
        g.curtain(ifloor(to.x + 0.5f), ifloor(to.y) - 1, ifloor(to.z + 0.5f), r - 0.4f, 2, 0.45f, s.leaves);
    }
    g.foliage(fork + Vec3{0, 3.4f, 0}, 3.0f, 1.8f, 3.0f, s.leaves, 0.3f);
}

void willow(Grower& g, Vec3 b) {
    const auto& s = B.wood[Willow];
    const int h = g.rng.range(5, 8);
    g.trunk(int(b.x), int(b.y) - 1, int(b.z), h + 2, s.log);
    const Vec3 top = b + Vec3{0, float(h), 0};
    for (int i = 0; i < 5; ++i) {
        const Vec3 to = top + g.around(float(i) * kTau / 5.f + g.rng.range(-0.3f, 0.3f), g.rng.range(2.2f, 3.2f), 1.2f);
        g.limb(top, to, s.log);
    }
    const float r = g.rng.range(3.6f, 4.8f);
    g.foliage(top + Vec3{0, 1.6f, 0}, r, 2.4f, r, s.leaves);
    g.curtain(int(b.x), ifloor(top.y + 0.6f), int(b.z), r - 0.3f, h - 1, 0.55f, s.leaves);
}

void palm(Grower& g, Vec3 b) {
    const auto& s = B.wood[Palm];
    const float a = g.rng.range(0.f, kTau), lean = g.rng.range(0.6f, 3.4f);
    const int h = g.rng.range(7, 12);
    Vec3 top = b;
    for (int i = 0; i <= h; ++i) {   // bends more towards the tip
        const float t = float(i) / float(h);
        top = b + g.around(a, lean * t * t, float(i));
        g.c.wood(ifloor(top.x + 0.5f), int(b.y) + i, ifloor(top.z + 0.5f), s.log);
    }
    const int x = ifloor(top.x + 0.5f), y = int(b.y) + h, z = ifloor(top.z + 0.5f);
    g.c.soft(x, y + 1, z, s.leaves);
    for (int i = 0; i < 8; ++i) {   // arching fronds
        const float f = float(i) * kTau / 8.f + g.rng.range(-0.15f, 0.15f);
        const int len = g.rng.range(3, 5);
        for (int k = 1; k <= len; ++k) {
            const float t = float(k) / 4.f;
            const Vec3 p = g.around(f, float(k), 1.2f * t * 1.6f - 1.7f * t * t);
            g.c.soft(x + ifloor(p.x + 0.5f), y + 1 + ifloor(p.y + 0.5f), z + ifloor(p.z + 0.5f), s.leaves);
        }
    }
}

void mangrove(Grower& g, Vec3 b) {
    const auto& s = B.wood[Willow];
    const int up = g.rng.range(3, 5), h = g.rng.range(4, 7);
    const Vec3 crown = b + Vec3{0, float(up), 0};
    for (int i = 0; i < 6; ++i) {   // stilt roots
        const float a = float(i) * kTau / 6.f + g.rng.range(-0.3f, 0.3f), r = g.rng.range(1.8f, 3.4f);
        const Vec3 foot = b + g.around(a, r, -3.f), elbow = b + g.around(a, r * 0.8f, float(up) * 0.5f);
        g.limb(crown, elbow, s.log);
        g.limb(elbow, foot, s.log);
    }
    g.trunk(int(b.x), int(crown.y), int(b.z), h, s.log);
    const Vec3 top = crown + Vec3{0, float(h), 0};
    for (int i = 0; i < 3; ++i) g.foliage(top + g.around(float(i) * 2.1f + g.rng.range(-0.4f, 0.4f), 1.9f, g.rng.range(-0.8f, 0.6f)), 2.5f, 1.7f, 2.5f, B.wood[Mahogany].leaves);
}

void deadTree(Grower& g, Vec3 b) {
    const BlockState log = B.deadLog;
    const int h = g.rng.range(4, 8);
    g.trunk(int(b.x), int(b.y) + 1, int(b.z), h, log);
    for (int i = g.rng.range(2, 4); i > 0; --i) {
        const Vec3 from = b + Vec3{0, float(h) * g.rng.range(0.5f, 1.f), 0};
        g.limb(from, from + g.around(g.rng.range(0.f, kTau), g.rng.range(1.5f, 3.f), g.rng.range(0.5f, 2.f)), log);
    }
}

void mushroom(Grower& g, Vec3 b, TreeKind kind) {
    const int x = int(b.x), y = int(b.y), z = int(b.z);
    if (kind == TreeKind::BrownMushroom) {
        const int h = g.rng.range(5, 8);
        g.trunk(x, y + 1, z, h, B.mushroomStem);
        const int r = g.rng.range(2, 3);
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) if (std::abs(dx) + std::abs(dz) < 2 * r) g.c.soft(x + dx, y + h + 1, z + dz, B.mushroomBrown);
        return;
    }
    const bool glow = kind == TreeKind::Glowcap;
    const int h = glow ? g.rng.range(5, 12) : g.rng.range(5, 8);
    const BlockState cap = glow ? B.mushroomGlow : B.mushroomRed;
    const float lean = glow ? g.rng.range(0.f, 1.6f) : 0.f, a = g.rng.range(0.f, kTau);
    Vec3 top = b;
    for (int i = 1; i <= h; ++i) {
        const float t = float(i) / float(h);
        top = b + g.around(a, lean * t * t, float(i));
        g.c.wood(ifloor(top.x + 0.5f), y + i, ifloor(top.z + 0.5f), B.mushroomStem);
    }
    const int tx = ifloor(top.x + 0.5f), tz = ifloor(top.z + 0.5f), ty = y + h;
    const float r = glow ? g.rng.range(2.6f, 3.9f) : 2.6f, height = glow ? 3.2f : 3.6f;
    for (int dy = -2; dy <= 3; ++dy)   // hollow bell
        for (int dz = -4; dz <= 4; ++dz)
            for (int dx = -4; dx <= 4; ++dx) {
                const float v = (float(dy) + 2.f) / height, d = std::sqrt(float(dx * dx + dz * dz)) / (r * std::sqrt(std::max(0.f, 1.f - v * v * 0.92f)) + 0.35f);
                const bool shell = d <= 1.f && (d > 1.f - 1.15f / r || dy >= 1);
                if (shell && v <= 1.02f) g.c.soft(tx + dx, ty + dy, tz + dz, cap);
                if (glow && dy == -2 && d <= 0.8f && d > 0.3f && g.noiseAt(tx + dx, ty, tz + dz) < 0.3f)
                    for (int k = 0; k < 1 + int(3.f * g.noiseAt(tx + dx, ty + 1, tz + dz)); ++k) g.c.soft(tx + dx, ty - 2 - k + 1, tz + dz, BlockState(B.glowVine + 1));
            }
}

void spire(Grower& g, Vec3 b, bool crystal) {
    const BlockState body = crystal ? B.crystal[g.rng.range(0, kCrystals - 1)] : B.packedIce;
    const float h = crystal ? g.rng.range(5.f, 15.f) : g.rng.range(7.f, 24.f), r = crystal ? g.rng.range(1.0f, 2.1f) : 1.3f + h * 0.11f;
    const Vec3 lean = g.around(g.rng.range(0.f, kTau), h * (crystal ? g.rng.range(0.1f, 0.4f) : g.rng.range(0.f, 0.12f)), 0);
    for (int i = -3; i <= int(h); ++i) {
        const float t = std::max(0.f, float(i) / h), rad = crystal ? r * (t < 0.7f ? 1.f : (1.f - t) / 0.3f) : r * (1.f - t);
        const Vec3 m = b + lean * t + Vec3{0, float(i), 0};
        const int n = ifloor(rad + 1);
        for (int dz = -n; dz <= n; ++dz)
            for (int dx = -n; dx <= n; ++dx) {
                const float d = crystal ? std::max(std::fabs(float(dx)), std::fabs(float(dx)) * 0.5f + std::fabs(float(dz)) * 0.87f) : std::sqrt(float(dx * dx + dz * dz));
                if (d <= rad + 0.2f) g.c.wood(ifloor(m.x + 0.5f) + dx, ifloor(m.y), ifloor(m.z + 0.5f) + dz, !crystal && g.noiseAt(ifloor(m.x) + dx, i, ifloor(m.z) + dz) < 0.25f ? B.blueIce : body);
            }
    }
}

void cactus(Grower& g, Vec3 b) {
    const int x = int(b.x), y = int(b.y), z = int(b.z), h = g.rng.range(4, 8);
    g.trunk(x, y + 1, z, h, B.cactus);
    for (int i = g.rng.range(0, 3); i > 0; --i) {
        const int d = g.rng.range(0, 3), at = g.rng.range(2, h - 2);
        g.c.wood(x + kFacingX[d], y + 1 + at, z + kFacingZ[d], B.cactus);
        g.trunk(x + 2 * kFacingX[d], y + 1 + at, z + 2 * kFacingZ[d], g.rng.range(2, 3), B.cactus);
    }
}

void boulder(Grower& g, Vec3 b) {
    const float r = g.rng.range(1.1f, 2.9f);
    const BlockState rock = g.rng.chance(0.4f) ? B.mossyCobblestone : g.rng.chance(0.5f) ? B.rock[Granite] : B.rock[Andesite];
    for (int k = 0; k < 2; ++k) {
        const Vec3 m = b + Vec3{g.rng.range(-1.f, 1.f), r * 0.3f, g.rng.range(-1.f, 1.f)};
        for (int y = ifloor(m.y - r) - 1; y <= ifloor(m.y + r); ++y)
            for (int z = ifloor(m.z - r); z <= ifloor(m.z + r) + 1; ++z)
                for (int x = ifloor(m.x - r); x <= ifloor(m.x + r) + 1; ++x) {
                    const Vec3 d{float(x) - m.x, (float(y) - m.y) * 1.25f, float(z) - m.z};
                    if (dot(d, d) < r * r * (0.8f + 0.4f * g.noiseAt(x, y, z))) g.c.wood(x, y, z, rock);
                }
    }
}

void fallenLog(Grower& g, Vec3 b, BlockState log) {
    const int d = g.rng.range(0, 1), len = g.rng.range(4, 7);
    for (int i = 0; i < len; ++i) {
        const int x = int(b.x) + (d ? i : 0), y = int(b.y) + 1, z = int(b.z) + (d ? 0 : i);
        g.c.wood(x, y, z, withAxis(log, d ? 1 : 2));
        if (g.noiseAt(x, y, z) < 0.45f) g.c.soft(x, y + 1, z, g.noiseAt(x, y, z) < 0.08f ? B.brownMushroom : B.mossCarpet);
    }
}

}  // namespace

void growTree(Canvas& c, TreeKind kind, int x, int y, int z, uint32_t seed) {
    Grower g{c, Rng(seed), seed};
    const Vec3 b{float(x), float(y), float(z)};
    switch (kind) {
        case TreeKind::Oak: oak(g, b, Oak, 1.f); break;
        case TreeKind::BigOak: bigOak(g, b); break;
        case TreeKind::Birch: birch(g, b); break;
        case TreeKind::Spruce: spruce(g, b, false); break;
        case TreeKind::TallSpruce: spruce(g, b, true); break;
        case TreeKind::Redwood: redwood(g, b); break;
        case TreeKind::Mahogany: mahogany(g, b); break;
        case TreeKind::JungleBush: g.trunk(x, y + 1, z, 2, B.wood[Mahogany].log); g.foliage(b + Vec3{0, 2.f, 0}, 2.5f, 1.7f, 2.5f, B.wood[Mahogany].leaves); break;
        case TreeKind::Acacia: acacia(g, b); break;
        case TreeKind::Maple: oak(g, b, Maple, 1.2f); break;
        case TreeKind::Cherry: cherry(g, b); break;
        case TreeKind::Willow: willow(g, b); break;
        case TreeKind::Palm: palm(g, b); break;
        case TreeKind::Mangrove: mangrove(g, b); break;
        case TreeKind::DeadTree: deadTree(g, b); break;
        case TreeKind::Bush: g.trunk(x, y + 1, z, 1, B.wood[Oak].log); g.foliage(b + Vec3{0, 1.3f, 0}, 1.7f, 1.3f, 1.7f, B.wood[Oak].leaves, 0.5f); break;
        case TreeKind::GiantCactus: cactus(g, b); break;
        case TreeKind::RedMushroom: case TreeKind::BrownMushroom: case TreeKind::Glowcap: mushroom(g, b, kind); break;
        case TreeKind::IceSpire: spire(g, b, false); break;
        case TreeKind::CrystalSpire: spire(g, b, true); break;
        case TreeKind::Boulder: boulder(g, b); break;
        case TreeKind::FallenLog: fallenLog(g, b, B.wood[seed & 1 ? Oak : Spruce].log); break;
    }
}

TreeOutline treeOutline(TreeKind kind) {
    switch (kind) {
        case TreeKind::Oak: return {9, 3, true};
        case TreeKind::BigOak: return {14, 6, true};
        case TreeKind::Birch: return {12, 2, true, 0.5f};
        case TreeKind::Spruce: return {12, 2, true, 0.15f};
        case TreeKind::TallSpruce: return {23, 3, true, 0.25f};
        case TreeKind::Redwood: return {50, 4, true, 0.42f};
        case TreeKind::Mahogany: return {29, 7, true, 0.62f};
        case TreeKind::JungleBush: return {3, 2, true, 0.f};
        case TreeKind::Acacia: return {8, 4, true, 0.65f};
        case TreeKind::Maple: return {10, 4, true};
        case TreeKind::Cherry: return {9, 5, true};
        case TreeKind::Willow: return {9, 4, true, 0.25f};
        case TreeKind::Palm: return {10, 3, true, 0.8f};
        case TreeKind::Mangrove: return {10, 3, true};
        case TreeKind::Glowcap: return {9, 3, false};
        case TreeKind::IceSpire: return {13, 2, false};
        case TreeKind::CrystalSpire: return {9, 1, false};
        default: return {0, 0, false};
    }
}

Wood treeWood(TreeKind kind) {
    switch (kind) {
        case TreeKind::Birch: return Birch;
        case TreeKind::Spruce: case TreeKind::TallSpruce: return Spruce;
        case TreeKind::Redwood: return Redwood;
        case TreeKind::Mahogany: case TreeKind::JungleBush: case TreeKind::Mangrove: return Mahogany;
        case TreeKind::Acacia: return Acacia;
        case TreeKind::Maple: return Maple;
        case TreeKind::Cherry: return Cherry;
        case TreeKind::Willow: return Willow;
        case TreeKind::Palm: return Palm;
        default: return Oak;
    }
}

bool isLarge(TreeKind k) { return k == TreeKind::Redwood || k == TreeKind::Mahogany || k == TreeKind::BigOak; }

}  // namespace bc
