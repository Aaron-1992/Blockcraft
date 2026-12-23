#include "worldgen/caves.h"

#include "core/noise.h"

namespace bc {

using noise::cellular2;
using noise::fbm2;
using noise::perlin2;
using noise::perlin3;

Caves::Field Caves::sample(float x, float y, float z) const {
    return {perlin3(x * (1 / 74.f), y * (1 / 46.f), z * (1 / 74.f), seed_ + 200), perlin3(x * (1 / 74.f), y * (1 / 46.f), z * (1 / 74.f), seed_ + 201),
            0.78f * perlin3(x * (1 / 104.f), y * (1 / 56.f), z * (1 / 104.f), seed_ + 202) + 0.34f * perlin3(x * (1 / 39.f), y * (1 / 27.f), z * (1 / 39.f), seed_ + 203)};
}

Caves::Column Caves::column(int xi, int zi, const bc::Column& c, float roof) const {
    const float x = float(xi), z = float(zi);
    Column k;
    k.roof = roof;
    k.ground = c.height;
    k.entrance = smoothstep(0.22f, 0.42f, perlin2(x * (1 / 83.f), z * (1 / 83.f), seed_ + 210)) * 0.95f;

    // the Deep
    const float region = smoothstep(-0.16f, 0.04f, fbm2(x * (1 / 1500.f), z * (1 / 1500.f), 2, seed_ + 211));
    k.deepFloor = 15.f + 15.f * fbm2(x * (1 / 150.f), z * (1 / 150.f), 3, seed_ + 212) + 2.2f * perlin2(x * (1 / 13.f), z * (1 / 13.f), seed_ + 213);
    k.deepFloor = std::max(k.deepFloor, 5.f);
    float height = 34.f + 34.f * fbm2(x * (1 / 230.f), z * (1 / 230.f), 2, seed_ + 214) + 9.f * perlin2(x * (1 / 31.f), z * (1 / 31.f), seed_ + 215) + 2.f * perlin2(x * (1 / 9.f), z * (1 / 9.f), seed_ + 216);
    k.deepRoof = std::min(k.deepFloor + height * region - 9.f * (1.f - region), std::min(roof, c.height - 14.f));
    const noise::Cell2 p = cellular2(x * (1 / 57.f) + 0.12f * perlin2(x * (1 / 21.f), z * (1 / 21.f), seed_ + 217), z * (1 / 57.f), seed_ + 218, 0.9f);
    k.pillar = p.d1 * 57.f / (3.5f + 6.f * hashFloat(mix32(p.id + 1)));

    // its regions
    const float wx = x + 40.f * fbm2(x * (1 / 110.f), z * (1 / 110.f), 2, seed_ + 220), wz = z + 40.f * fbm2(x * (1 / 110.f), z * (1 / 110.f), 2, seed_ + 221);
    const noise::Cell2 cell = cellular2(wx * (1 / 340.f), wz * (1 / 340.f), seed_ + 222);
    k.border = (cell.d2 - cell.d1) * 170.f;
    const float r = hashFloat(mix32(cell.id + 9));
    k.deep = r < 0.27f ? CaveBiome::Fungal : r < 0.47f ? CaveBiome::Lush : r < 0.63f ? CaveBiome::Crystal : r < 0.80f ? CaveBiome::Dripstone : CaveBiome::Magma;
    const float u = hashFloat(mix32(cellular2(wx * (1 / 190.f), wz * (1 / 190.f), seed_ + 223).id));
    k.upper = u < 0.40f ? CaveBiome::Bare : u < 0.62f ? CaveBiome::Dripstone : u < 0.80f ? CaveBiome::Lush : u < 0.90f ? CaveBiome::Fungal : CaveBiome::Crystal;
    if (c.temperature < -0.5f && u < 0.7f) k.upper = CaveBiome::Frost;
    if (c.volcanic > 0.3f) k.upper = CaveBiome::Magma;

    // ravines run for hundreds of blocks but are only a few blocks wide
    const float where = smoothstep(0.16f, 0.30f, perlin2(x * (1 / 370.f), z * (1 / 370.f), seed_ + 230));
    if (where > 0.f) {
        const float line = std::fabs(perlin2(x * (1 / 240.f), z * (1 / 240.f), seed_ + 231) + 0.05f * perlin2(x * (1 / 29.f), z * (1 / 29.f), seed_ + 232));
        k.ravine = (5.5f - line * 170.f) * where;
        k.ravineFloor = std::max(c.height - 58.f - 34.f * perlin2(x * (1 / 120.f), z * (1 / 120.f), seed_ + 233), 30.f);
    }
    return k;
}

bool Caves::openNearSurface(int x, int y, int z, const bc::Column& c) const {
    const Column k = column(x, z, c, 1e9f);
    if (k.entrance <= 0.f && k.ravine <= -2.f) return false;
    const int bx = x & ~3, by = y & ~3, bz = z & ~3;
    const float u = float(x - bx) * 0.25f, v = float(y - by) * 0.25f, w = float(z - bz) * 0.25f;
    Field f{0, 0, 0};
    for (int i = 0; i < 8; ++i) {
        const Field s = sample(float(bx + (i & 1) * 4), float(by + (i >> 1 & 1) * 4), float(bz + (i >> 2) * 4));
        const float t = (i & 1 ? u : 1 - u) * (i & 2 ? v : 1 - v) * (i & 4 ? w : 1 - w);
        f.a += t * s.a; f.b += t * s.b; f.hall += t * s.hall;
    }
    return open(k, f, y);
}

}  // namespace bc
