#include "worldgen/generator.h"

#include <algorithm>
#include <cstring>

#include "core/noise.h"
#include "worldgen/canvas.h"
#include "worldgen/trees.h"

namespace bc {

using noise::fbm2;
using noise::perlin2;

namespace {
constexpr float kFreezing = -0.5f;
constexpr int kLattice = 4;
size_t at(int x, int y, int z) { return Canvas::index(x, y, z); }
}  // namespace

// Everything known about the chunk while it is being made.
struct Generator::Work {
    ChunkPos pos;
    int x0, z0;
    Terrain::Area area;
    std::vector<BlockState>& v;                  // the blocks
    Canvas canvas;
    std::array<Column, 34 * 34> columns;         // with a border of one
    std::array<Geology::Column, 1024> rock;
    std::array<Caves::Column, 1024> cave;
    std::array<int, 1024> ground;                // topmost solid block before caves
    std::array<float, 1024> slope;               // steepness between neighbouring columns
    int highest = 0;

    Work(const Terrain& t, ChunkPos p, std::vector<BlockState>& buffer)
        : pos(p), x0(p.x * kChunk), z0(p.z * kChunk), area(t, x0 - kTreeReach - 8, z0 - kTreeReach - 8, x0 + kChunk + kTreeReach + 8, z0 + kChunk + kTreeReach + 8),
          v(buffer), canvas(buffer.data(), x0, z0) {}

    const Column& column(int x, int z) const { return columns[size_t((z + 1) * 34 + x + 1)]; }   // local, -1 .. 32
    Column columnAt(int x, int z) const { return x >= -1 && z >= -1 && x <= 32 && z <= 32 ? column(x, z) : area.at(x0 + x, z0 + z); }
};

Generator::Generator(std::shared_ptr<const Atlas> atlas)
    : terrain_(atlas), caves_(terrain_.seed() + 7), geology_(terrain_.seed() + 9), flora_(terrain_, caves_), seed_(terrain_.seed() + 500) {}

std::unique_ptr<Chunk> Generator::generate(ChunkPos pos) const {
    static thread_local std::vector<BlockState> buffer;
    buffer.assign(size_t(kChunk) * kChunk * kHeight, 0);
    auto w = std::make_unique<Work>(terrain_, pos, buffer);
    for (int z = -1; z <= 32; ++z)
        for (int x = -1; x <= 32; ++x) w->columns[size_t((z + 1) * 34 + x + 1)] = w->area.at(w->x0 + x, w->z0 + z);

    raiseRock(*w);
    sowOres(*w);
    hollowOut(*w);
    pourWater(*w);
    coverSurface(*w);
    hangIslands(*w);
    furnishCaves(*w);
    growPlants(*w);
    layDownSnow(*w);

    auto chunk = std::make_unique<Chunk>();
    chunk->pos = pos;
    finish(*w, *chunk);
    return chunk;
}

void Generator::raiseRock(Work& w) const {
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const size_t i = size_t(z * kChunk + x);
            const Column& c = w.column(x, z);
            const int wx = w.x0 + x, wz = w.z0 + z;
            w.ground[i] = terrain_.groundAt(c, wx, wz);
            w.slope[i] = std::max(std::fabs(w.column(x + 1, z).height - w.column(x - 1, z).height), std::fabs(w.column(x, z + 1).height - w.column(x, z - 1).height)) * 0.5f;
            w.rock[i] = geology_.column(wx, wz, c, terrain_.karstRegion(float(wx), float(wz)));
            w.highest = std::max(w.highest, w.ground[i]);
        }
    for (int y = 0; y <= w.highest; ++y) {
        BlockState* layer = &w.v[at(0, y, 0)];
        for (int i = 0; i < 1024; ++i)
            if (y <= w.ground[size_t(i)]) layer[i] = w.rock[size_t(i)].rock(y);
    }
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const int wx = w.x0 + x, wz = w.z0 + z;
            for (int y = 0; y < 4; ++y)
                if (y == 0 || int(hash3(wx, y, wz, seed_ + 1) & 3) >= y) w.v[at(x, y, z)] = B.bedrock;
            const Column& c = w.column(x, z);
            if (c.roughness >= 0.5f)   // undercut cliffs
                for (int y = w.ground[size_t(z * kChunk + x)]; y > int(c.height - c.roughness) - 1; --y)
                    if (!terrain_.solidAt(c, wx, y, wz)) w.v[at(x, y, z)] = 0;
        }
}

void Generator::sowOres(Work& w) const {
    struct Vein { Ore ore; float perChunk; int low, high; float size; };
    static const Vein veins[] = {{Coal, 26, 50, 330, 2.0f}, {Copper, 18, 40, 240, 2.0f}, {Iron, 24, 12, 300, 1.7f}, {Gold, 7, 5, 95, 1.5f},
                                 {Lapis, 5, 5, 85, 1.4f}, {Ruby, 4, 5, 70, 1.2f}, {Emerald, 5, 160, 400, 1.0f}, {Diamond, 5, 4, 48, 1.2f}};
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {   // veins of the neighbours reach over the border
            Rng rng(seed_, w.pos.x + dx, w.pos.z + dz, 61);
            const int cx = w.x0 + dx * kChunk, cz = w.z0 + dz * kChunk;
            for (const Vein& vein : veins) {
                const int n = int(vein.perChunk) + int(rng.chance(vein.perChunk - std::floor(vein.perChunk)));
                for (int k = 0; k < n; ++k) {
                    Vec3 p{float(cx + rng.range(0, 31)), float(vein.low) + float(vein.high - vein.low) * (rng.unit() + rng.unit()) * 0.5f, float(cz + rng.range(0, 31))};
                    const uint32_t shape = rng.next();
                    if (p.y > float(w.highest) || p.x < float(w.x0 - 9) || p.x > float(w.x0 + 41) || p.z < float(w.z0 - 9) || p.z > float(w.z0 + 41)) continue;
                    Rng r(shape);
                    Vec3 dir = normalize(Vec3{r.range(-1.f, 1.f), r.range(-0.5f, 0.5f), r.range(-1.f, 1.f)});
                    for (int s = r.range(2, 5); s > 0; --s, p += dir * 1.4f) {   // a string of overlapping lumps
                        const float rad = vein.size * r.range(0.55f, 1.05f);
                        for (int y = ifloor(p.y - rad); y <= ifloor(p.y + rad); ++y)
                            for (int z = ifloor(p.z - rad); z <= ifloor(p.z + rad); ++z)
                                for (int x = ifloor(p.x - rad); x <= ifloor(p.x + rad); ++x) {
                                    const Vec3 d{float(x) + 0.5f - p.x, float(y) + 0.5f - p.y, float(z) + 0.5f - p.z};
                                    if (dot(d, d) > rad * rad || !w.canvas.inside(x, y, z)) continue;
                                    const int host = Geology::rockIndex(w.canvas.get(x, y, z));
                                    if (host >= 0) w.canvas.set(x, y, z, BlockState(B.ore[vein.ore] + host));
                                }
                    }
                }
            }
            // geodes: a shell of basalt around glowing crystals
            if (rng.chance(0.07f)) {
                const Vec3 p{float(cx + rng.range(0, 31)), float(rng.range(24, 130)), float(cz + rng.range(0, 31))};
                const float rad = rng.range(5.f, 9.f);
                const int kind = rng.range(0, kCrystals - 1);
                const uint32_t salt = rng.next();
                if (p.x < float(w.x0) - 11 || p.x > float(w.x0) + 43 || p.z < float(w.z0) - 11 || p.z > float(w.z0) + 43) continue;
                for (int y = ifloor(p.y - rad - 1); y <= ifloor(p.y + rad + 1); ++y)
                    for (int z = ifloor(p.z - rad - 1); z <= ifloor(p.z + rad + 1); ++z)
                        for (int x = ifloor(p.x - rad - 1); x <= ifloor(p.x + rad + 1); ++x) {
                            if (!w.canvas.inside(x, y, z)) continue;
                            const float d = length(Vec3{float(x) - p.x, float(y) - p.y, float(z) - p.z}) + 1.3f * noise::perlin3(float(x) * 0.21f, float(y) * 0.21f, float(z) * 0.21f, salt);
                            if (d > rad || w.canvas.get(x, y, z) == 0) continue;
                            w.canvas.set(x, y, z, d > rad - 1.4f ? B.rock[Basalt] : d > rad - 2.4f ? B.travertine : d > rad - 3.4f ? B.crystal[kind] : BlockState(0));
                        }
            }
        }
}

void Generator::hollowOut(Work& w) const {
    // Caves keep away from water: the lowest water bed nearby is a roof for them.
    constexpr int n = kChunk / kLattice + 1;                 // lattice points per side
    std::array<float, size_t((n + 2) * (n + 2))> bed;
    for (int j = 0; j < n + 2; ++j)
        for (int i = 0; i < n + 2; ++i) {
            const Column c = w.columnAt((i - 1) * kLattice, (j - 1) * kLattice);
            bed[size_t(j * (n + 2) + i)] = c.wet() || c.bank < 5.f ? std::min(c.height, c.wet() ? c.height : 1e9f) - 9.f - c.roughness : 1e9f;
        }
    std::array<float, size_t(n * n)> roof;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            float low = 1e9f;
            for (int k = 0; k < 9; ++k) low = std::min(low, bed[size_t((j + k / 3) * (n + 2) + i + k % 3)]);
            roof[size_t(j * n + i)] = low;
        }
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const int i = x / kLattice, j = z / kLattice;
            const float r = std::min({roof[size_t(j * n + i)], roof[size_t(j * n + i + 1)], roof[size_t((j + 1) * n + i)], roof[size_t((j + 1) * n + i + 1)]});
            w.cave[size_t(z * kChunk + x)] = caves_.column(w.x0 + x, w.z0 + z, w.column(x, z), r);
        }

    // Smooth fields on a lattice, interpolated in between.
    using Plane = std::array<Caves::Field, size_t(n * n)>;
    auto sample = [&](Plane& p, int y) {
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) p[size_t(j * n + i)] = caves_.sample(float(w.x0 + i * kLattice), float(y), float(w.z0 + j * kLattice));
    };
    Plane low, high;
    sample(high, 0);
    for (int y0 = 0; y0 <= w.highest; y0 += kLattice) {
        low = high;
        sample(high, y0 + kLattice);
        for (int y = y0; y < y0 + kLattice && y < kHeight; ++y) {
            const float v = float(y - y0) * (1.f / kLattice);
            BlockState* layer = &w.v[at(0, y, 0)];
            for (int z = 0; z < kChunk; ++z) {
                const int j = z / kLattice;
                const float t = float(z % kLattice) * (1.f / kLattice);
                for (int i = 0; i < n - 1; ++i) {
                    auto edge = [&](int di) {
                        const Caves::Field &a = low[size_t(j * n + i + di)], &b = high[size_t(j * n + i + di)], &c = low[size_t((j + 1) * n + i + di)], &d = high[size_t((j + 1) * n + i + di)];
                        auto mix = [&](float p, float q, float r, float s) { return lerp(lerp(p, q, v), lerp(r, s, v), t); };
                        return Caves::Field{mix(a.a, b.a, c.a, d.a), mix(a.b, b.b, c.b, d.b), mix(a.hall, b.hall, c.hall, d.hall)};
                    };
                    const Caves::Field a = edge(0), b = edge(1);
                    for (int k = 0; k < kLattice; ++k) {
                        const float u = float(k) * (1.f / kLattice);
                        const int c = z * kChunk + i * kLattice + k;
                        if (layer[c] == 0 || layer[c] == B.bedrock) continue;
                        if (caves_.open(w.cave[size_t(c)], {lerp(a.a, b.a, u), lerp(a.b, b.b, u), lerp(a.hall, b.hall, u)}, y)) {
                            // Liquid pools on the floor of the Deep and follows it: a skin over the rock, never a slab
                            // sliced at one height across a passage mouth. Upper caves stay dry.
                            const Caves::Column& cc = w.cave[size_t(c)];
                            const float poolTop = cc.deepRoof > cc.deepFloor ? std::min(float(Caves::kLiquidLevel), cc.deepFloor + 1.5f) : -1.f;
                            const BlockState below = y > 0 ? w.v[size_t(at(i * kLattice + k, y - 1, z))] : B.bedrock;
                            layer[c] = float(y) <= poolTop && below != 0 && below != B.air ? (cc.deep == CaveBiome::Magma ? B.lava : B.water) : B.air;
                        }
                    }
                }
            }
        }
    }
}

void Generator::pourWater(Work& w) const {
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const Column& c = w.column(x, z);
            if (!c.wet()) continue;
            for (int y = c.waterTop; y > w.ground[size_t(z * kChunk + x)]; --y)
                if (w.v[at(x, y, z)] == 0) w.v[at(x, y, z)] = c.lava ? B.lava : B.water;
        }
}

Cover groundCover(const Column& c, float slope, int x, int z, uint32_t seed) {
    const BiomeInfo& b = biomeInfo(c.biome);
    const float fx = float(x), fz = float(z);
    const float grain = hashFloat(hash2(x, z, seed + 70));
    const float patch = perlin2(fx * (1 / 13.f), fz * (1 / 13.f), seed + 71) + 0.35f * (grain - 0.5f);
    const float h = c.height - float(kSeaLevel);

    if (c.lava) return {B.magma, B.rock[Basalt], 2};
    if (c.wet()) {   // beds of rivers, lakes and the sea
        const float depth = float(c.waterTop) - c.height;
        if (c.biome == Biome::Volcano || c.volcanic > 0.5f) return {B.blackSand, B.blackSand, 3};
        if (c.biome == Biome::Swamp || c.biome == Biome::Mangrove || c.biome == Biome::SaltMarsh) return {B.mud, B.mud, 3};
        if (c.sea) {
            if (slope > 1.3f) return {0, 0, 0};
            if (depth > 48.f) return patch > 0.25f ? Cover{B.clay, B.clay, 2} : Cover{B.gravel, B.gravel, 3};
            return patch > 0.32f ? Cover{B.gravel, B.gravel, 3} : patch < -0.42f ? Cover{B.clay, B.clay, 2} : Cover{b.top, b.under, 4};
        }
        return patch > 0.18f ? Cover{B.gravel, B.gravel, 2} : patch < -0.25f ? Cover{B.clay, B.clay, 2} : c.temperature < -0.2f ? Cover{B.gravel, B.gravel, 3} : Cover{B.sand, B.sand, 3};
    }
    if (c.bank < 1.8f && h < 90.f && slope < 0.9f) return patch > 0.1f ? Cover{B.gravel, B.gravel, 2} : patch < -0.2f ? Cover{B.mud, B.clay, 2} : Cover{b.top, b.under, 3};

    const float steep = slope + 0.25f * patch;
    switch (c.biome) {
        case Biome::Volcano: {
            const float crack = 1.f - std::fabs(perlin2(fx * (1 / 17.f), fz * (1 / 17.f), seed + 72)) * 7.f;
            if (crack > 0.55f && h > 40.f) return {B.magma, B.rock[Basalt], 2};
            if (steep > 1.1f) return {B.rock[Basalt], B.rock[Basalt], 1};
            return patch > 0.1f ? Cover{B.scoria, B.scoria, 3} : patch < -0.3f ? Cover{B.ash, B.scoria, 2} : Cover{B.rock[Basalt], B.rock[Tuff], 3};
        }
        case Biome::AshWaste: return patch > 0.35f ? Cover{B.scoria, B.scoria, 2} : Cover{B.ash, B.scoria, 3};
        case Biome::IceSheet: case Biome::FrozenPeaks:
            if (steep > 1.7f) return c.biome == Biome::IceSheet ? Cover{B.packedIce, B.blueIce, 6} : Cover{0, 0, 0};
            return {B.snow, steep > 1.0f ? B.packedIce : B.snow, c.biome == Biome::IceSheet ? 9 : 3};
        case Biome::RockyPeaks: return steep < 0.55f && patch > 0.f ? Cover{B.gravel, B.gravel, 2} : steep < 0.8f && patch < -0.35f ? Cover{B.grass, B.dirt, 1} : Cover{0, 0, 0};
        case Biome::Badlands: return steep > 0.8f || h > 24.f + 6.f * patch ? Cover{0, 0, 0} : Cover{b.top, b.under, 3};
        case Biome::SaltFlat: {
            const noise::Cell2 cell = noise::cellular2(fx * (1 / 6.5f), fz * (1 / 6.5f), seed + 73);
            return {cell.d2 - cell.d1 < 0.11f ? B.travertine : B.salt, B.salt, 3};
        }
        case Biome::DuneSea: return {B.sand, B.sand, 6};
        case Biome::Desert: if (steep > 1.0f) return {0, 0, 0}; return {b.top, grain < 0.4f ? B.sand : b.under, 4};
        case Biome::StonyShore: return patch > 0.0f ? Cover{B.gravel, B.gravel, 2} : Cover{0, 0, 0};
        default: break;
    }
    if (steep > 1.55f) return {0, 0, 0};                      // too steep for soil
    if (steep > 1.15f) return patch > 0.05f ? Cover{B.gravel, B.gravel, 2} : patch < -0.22f && c.humidity > 0.4f ? Cover{B.moss, B.dirt, 1} : Cover{0, 0, 0};
    if (steep > 0.85f && patch > 0.2f) return {B.coarseDirt, B.dirt, 2};
    if (c.biome == Biome::Steppe || c.biome == Biome::Shrubland || c.biome == Biome::Tundra) if (patch > 0.46f) return {B.coarseDirt, b.under, 3};
    if (c.biome == Biome::Taiga && patch > 0.12f) return {B.grass, B.dirt, 3};
    if ((c.biome == Biome::Jungle || c.biome == Biome::KarstJungle || c.biome == Biome::StonePillars) && patch > 0.48f) return {B.moss, B.dirt, 3};
    if (c.biome == Biome::Swamp && patch > 0.40f) return {B.mud, B.mud, 3};
    return {b.top, b.under, 3 + int(grain * 2.f)};
}

void Generator::coverSurface(Work& w) const {
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const size_t i = size_t(z * kChunk + x);
            const Column& c = w.column(x, z);
            const Cover cover = groundCover(c, w.slope[i], w.x0 + x, w.z0 + z, seed_);
            int y = w.ground[i];
            if (cover.depth > 0) {
                int left = cover.depth, layers = 0;
                bool top = true;
                for (; y > 4 && left > 0 && layers < 14; --y, ++layers) {
                    BlockState& b = w.v[at(x, y, z)];
                    if (b == 0 || hasFlag(b, kWater | kLava)) { top = true; continue; }   // below an overhang the soil starts again
                    b = top ? cover.top : cover.under;
                    if (top && c.wet() && b == B.grass) b = B.dirt;
                    top = false;
                    --left;
                }
            }
            if (c.wet() && !c.lava) {   // frozen water
                const int wx = w.x0 + x, wz = w.z0 + z;
                if (c.sea && c.biome == Biome::FrozenOcean) {
                    const float floe = perlin2(float(wx) * (1 / 23.f), float(wz) * (1 / 23.f), seed_ + 80) + 0.4f * perlin2(float(wx) * (1 / 7.f), float(wz) * (1 / 7.f), seed_ + 81);
                    if (floe > -0.12f) w.v[at(x, c.waterTop, z)] = floe > 0.22f ? B.packedIce : B.ice;
                    const noise::Cell2 berg = noise::cellular2(float(wx) * (1 / 58.f), float(wz) * (1 / 58.f), seed_ + 82, 0.8f);
                    const float r = hashFloat(mix32(berg.id + 1)), body = 0.12f + 0.20f * r - berg.d1 - 0.05f * perlin2(float(wx) * (1 / 9.f), float(wz) * (1 / 9.f), seed_ + 83);
                    if (r > 0.45f && body > 0.f) {
                        const int up = int(body * 95.f * r), down = int(body * 130.f * r) + 2;
                        for (int q = std::max(c.waterTop - down, w.ground[i] + 1); q <= c.waterTop + up; ++q) w.v[at(x, q, z)] = q > c.waterTop + up - 2 ? B.snow : (hash3(wx, q >> 1, wz, 5) & 7) ? B.packedIce : B.blueIce;
                    }
                } else if (c.temperature < kFreezing) w.v[at(x, c.waterTop, z)] = B.ice;
            }
        }
}

void Generator::hangIslands(Work& w) const {
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const Column& c = w.column(x, z);
            const size_t i = size_t(z * kChunk + x);
            if (c.hasIsland()) {
                const int top = ifloor(c.islandTop), bottom = ifloor(c.islandBottom);
                for (int y = bottom; y <= top; ++y) {
                    const int depth = top - y;
                    const uint32_t h = hash3(w.x0 + x, y, w.z0 + z, seed_ + 7);
                    w.v[at(x, y, z)] = depth == 0 && c.islandWater < 0 ? B.grass : depth < 4 ? B.dirt : w.rock[i].rock(y);
                    if (y == bottom && h % 173 == 0) w.v[at(x, y, z)] = B.crystal[h >> 8 & 3];   // now and then the root ends in crystal
                    else if (y == bottom && h % 29 == 0) w.v[at(x, y, z)] = B.rock[Basalt];
                }
                for (int y = top + 1; y <= c.islandWater; ++y) w.v[at(x, y, z)] = B.water;
            }
            if (c.fallTop >= 0) {
                // A fall off the island's edge, thinning as it drops and giving out long before the ground: a solid
                // pillar of water to the valley floor looked like a mistake glued to the island's underside.
                const int lowest = std::max(w.ground[i] + 1, c.fallTop - 38);
                for (int y = c.fallTop; y >= lowest && w.v[at(x, y, z)] == 0; --y) {
                    if (y < c.fallTop - 20 && hash3(w.x0 + x, y, w.z0 + z, seed_ + 5) % 3 == 0) continue;
                    w.v[at(x, y, z)] = BlockState(B.water + 8);
                }
            }
        }
}

void Generator::furnishCaves(Work& w) const {
    struct Look { BlockState floor, ceiling; float cover; };
    static const Look looks[size_t(CaveBiome::Count)] = {{0, 0, 0}, {B.moss, B.moss, 0.85f}, {B.travertine, B.travertine, 0.35f}, {0, 0, 0}, {B.mycelium, 0, 0.9f}, {B.packedIce, B.packedIce, 0.6f}, {B.rock[Basalt], B.rock[Basalt], 0.8f}};
    std::vector<TreeSpot> giants;
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const size_t i = size_t(z * kChunk + x);
            const int wx = w.x0 + x, wz = w.z0 + z, limit = std::min(w.ground[i] - 5, kHeight - 2);
            const Caves::Column& k = w.cave[i];
            for (int y = 4; y <= limit; ++y) {
                const BlockState here = w.v[at(x, y, z)];
                if (here != 0 && !hasFlag(here, kWater | kLava)) continue;
                const BlockState below = w.v[at(x, y - 1, z)], above = w.v[at(x, y + 1, z)];
                const bool floor = hasFlag(below, kOpaque) && below != B.bedrock, ceiling = hasFlag(above, kOpaque);
                if (!floor && !ceiling) continue;
                const bool deep = float(y) < k.deepRoof + 3.f && k.deepRoof > k.deepFloor;
                const CaveBiome biome = deep ? k.deep : k.upper;
                const Look& look = looks[size_t(biome)];
                const uint32_t h = hash3(wx, y, wz, seed_ + 90);
                const float r = hashFloat(h), r2 = hashFloat(mix32(h + 1));
                const float patch = 0.5f + perlin2(float(wx) * (1 / 11.f), float(wz + y * 3) * (1 / 11.f), seed_ + 91);
                const bool dry = here == 0;
                if (floor && look.floor && patch < look.cover + 0.2f && dry) w.v[at(x, y - 1, z)] = look.floor;
                if (ceiling && look.ceiling && patch < look.cover) w.v[at(x, y + 1, z)] = look.ceiling;
                // Room to the opposite side, for things that stand or hang
                auto room = [&](int dir, int want) { int n = 0; while (n < want && y + n * dir > 4 && y + n * dir < limit && w.v[at(x, y + n * dir, z)] == 0) ++n; return n; };

                if (!dry) {
                    if (floor && biome != CaveBiome::Magma && r < 0.06f && here == B.water) w.v[at(x, y, z)] = B.seagrass;
                    continue;
                }
                switch (biome) {
                    case CaveBiome::Lush:
                        if (floor && r < 0.30f) w.v[at(x, y, z)] = r < 0.05f ? B.fern : r < 0.12f ? B.shortGrass : r < 0.13f ? B.flower[11] : r < 0.22f ? B.mossCarpet : B.air;
                        if (ceiling && r2 < 0.09f) for (int n = room(-1, 2 + int(r * 14.f)), q = 0; q < n - 1; ++q) w.v[at(x, y - q, z)] = BlockState(B.glowVine + (hash3(wx, y - q, wz, 7) % 3 == 0));
                        if (ceiling && r2 > 0.985f) w.v[at(x, y + 1, z)] = B.glowMoss;
                        break;
                    case CaveBiome::Dripstone: case CaveBiome::Frost: {
                        const bool frost = biome == CaveBiome::Frost;
                        const float field = smoothstep(0.35f, 0.75f, patch);
                        if ((ceiling && r < 0.16f * field) || (floor && r2 < 0.13f * field)) {   // tips point into the room
                            const int dir = ceiling && r < 0.16f * field ? -1 : 1;
                            const int len = std::min(room(dir, 8), 1 + int(hashFloat(mix32(h + 2)) * 5.f * field + 0.6f));
                            for (int q = 0; q < len; ++q) w.v[at(x, y + q * dir, z)] = BlockState((frost ? B.icicle : B.spike) + (dir > 0 ? 4 : 0) + std::min(len - 1 - q, 3));
                        }
                        if (frost && floor && r > 0.93f) w.v[at(x, y - 1, z)] = B.blueIce;
                        break;
                    }
                    case CaveBiome::Crystal: {
                        const int kind = int(hash2(wx >> 5, (wz >> 5) + (y >> 5) * 57, seed_ + 92) % kCrystals);
                        const float vein = smoothstep(0.55f, 0.85f, patch);
                        if (floor && r < 0.6f * vein) w.v[at(x, y - 1, z)] = B.crystal[kind];
                        if (ceiling && r2 < 0.6f * vein) w.v[at(x, y + 1, z)] = B.crystal[kind];
                        if (floor && r2 < 0.05f + 0.35f * vein) w.v[at(x, y, z)] = BlockState(B.cluster[kind] + 3);       // grows up
                        else if (ceiling && r < 0.04f + 0.30f * vein) w.v[at(x, y, z)] = BlockState(B.cluster[kind] + 2);  // hangs down
                        break;
                    }
                    case CaveBiome::Fungal:
                        if (floor && r < 0.11f) w.v[at(x, y, z)] = r < 0.055f ? B.glowcap : r < 0.08f ? B.brownMushroom : B.redMushroom;
                        if (floor && deep && r2 < 0.012f && x > 4 && z > 4 && x < 27 && z < 27 && room(1, 13) >= 13)
                            giants.push_back({wx, y - 1, wz, r < 0.7f ? TreeKind::Glowcap : TreeKind::BrownMushroom, h});
                        if (ceiling && r2 < 0.03f) w.v[at(x, y + 1, z)] = B.glowMoss;
                        break;
                    case CaveBiome::Magma:
                        if (floor && patch > 0.62f) w.v[at(x, y - 1, z)] = B.magma;
                        else if (floor && r < 0.02f) w.v[at(x, y - 1, z)] = B.obsidian;
                        break;
                    default:
                        if (floor && patch > 0.92f) w.v[at(x, y - 1, z)] = B.gravel;
                        break;
                }
            }
        }
    for (const TreeSpot& s : giants) growTree(w.canvas, s.kind, s.x, s.y, s.z, s.seed);
}

void Generator::growPlants(Work& w) const {
    for (const TreeSpot& s : flora_.trees(w.area, w.x0, w.z0, w.x0 + kChunk - 1, w.z0 + kChunk - 1)) {
        growTree(w.canvas, s.kind, s.x, s.y, s.z, s.seed);
        if (w.canvas.get(s.x, s.y, s.z) == B.grass) w.canvas.set(s.x, s.y, s.z, B.dirt);
    }

    auto grows = [](BlockState soil) { return soil == B.grass || soil == B.podzol || soil == B.mycelium || soil == B.moss || soil == B.mud || soil == B.dirt || soil == B.coarseDirt; };
    auto sow = [&](int x, int y, int z, BlockState p) {
        if (!p || y + 2 >= kHeight || w.v[at(x, y, z)] != 0) return;
        const Shape shape = info(p).shape;
        if (p == B.bamboo) { for (int k = 0, n = 5 + int(hash2(w.x0 + x, w.z0 + z, 3) % 9); k < n && w.v[at(x, y + k, z)] == 0; ++k) w.v[at(x, y + k, z)] = p; return; }
        if (p == B.cactus) { for (int k = 0, n = 1 + int(hash2(w.x0 + x, w.z0 + z, 3) % 3); k < n; ++k) if (w.v[at(x, y + k, z)] == 0) w.v[at(x, y + k, z)] = p; return; }
        if (shape == Shape::TallCross) { if (w.v[at(x, y + 1, z)] != 0) return; w.v[at(x, y + 1, z)] = BlockState(p + 1); }
        w.v[at(x, y, z)] = p == B.berryBush ? BlockState(p + hash2(x, z, 9) % 3) : p;
    };
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const size_t i = size_t(z * kChunk + x);
            const Column& c = w.column(x, z);
            const int y = w.ground[i], wx = w.x0 + x, wz = w.z0 + z;
            const BlockState soil = w.v[at(x, y, z)];
            if (c.hasIsland()) sow(x, ifloor(c.islandTop) + 1, z, flora_.plant(wx, wz, Biome::Skylands));
            if (c.wet()) {
                if (c.lava || c.temperature < kFreezing) continue;
                const int depth = c.waterTop - y;
                const BlockState p = flora_.plant(wx, wz, c.sea ? c.biome : Biome::Ocean);
                BlockState& first = w.v[at(x, y + 1, z)];
                if (c.sea && c.biome == Biome::CoralReef) {   // reefs grow in heads and ridges
                    const float reef = perlin2(float(wx) * (1 / 9.f), float(wz) * (1 / 9.f), seed_ + 95) + 0.5f * perlin2(float(wx) * (1 / 4.f), float(wz) * (1 / 4.f), seed_ + 96);
                    const int kind = int(hash2(wx >> 2, wz >> 2, seed_ + 97) % 5), tall = std::min(int((reef - 0.08f) * 11.f), depth - 1);
                    for (int k = 1; k <= tall; ++k) w.v[at(x, y + k, z)] = B.coral[kind];
                    if (tall > 0 && tall < depth - 1 && (hash2(wx, wz, 98) & 3) == 0) { w.v[at(x, y + tall + 1, z)] = B.coralFan[kind]; continue; }
                    if (tall > 0) continue;
                }
                if (first != B.water) continue;
                if (p == B.kelp) {
                    const int n = std::min(depth - 1, 4 + int(hash2(wx, wz, seed_ + 99) % 22));
                    for (int k = 1; k <= n; ++k) w.v[at(x, y + k, z)] = BlockState(B.kelp + (k == n));
                } else if (p && hasFlag(p, kWater) && depth > 1) first = p;
                if (!c.sea && depth <= 3 && c.humidity > 0.35f && w.slope[i] < 0.6f && perlin2(float(wx) * (1 / 7.f), float(wz) * (1 / 7.f), seed_ + 94) > 0.28f && (hash2(wx, wz, 12) & 3) == 0 && w.v[at(x, c.waterTop + 1, z)] == 0)
                    w.v[at(x, c.waterTop + 1, z)] = B.lilyPad;
                continue;
            }
            const BlockState p = flora_.plant(wx, wz, c.biome);
            const bool sandy = soil == B.sand || soil == B.redSand;
            if (p == B.reeds ? c.bank < 4.f || c.biome == Biome::Swamp || c.biome == Biome::Mangrove || c.biome == Biome::SaltMarsh
                             : p && (grows(soil) || (sandy && (p == B.cactus || p == B.deadBush || p == B.dryGrass)) || (p == B.deadBush && soil == B.ash))) {
                if (p != B.cactus || (x > 0 && z > 0 && x < 31 && z < 31)) sow(x, y + 1, z, p);
            } else if (c.bank < 2.5f && c.temperature > -0.35f && c.slope < 0.5f && soil != 0 && hashFloat(hash2(wx, wz, seed_ + 93)) < 0.22f) {
                sow(x, y + 1, z, B.reeds);
            }
        }
}

void Generator::layDownSnow(Work& w) const {
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const size_t i = size_t(z * kChunk + x);
            const Column& c = w.column(x, z);
            const int wx = w.x0 + x, wz = w.z0 + z;
            const float cold = kFreezing - c.temperature + 0.03f * perlin2(float(wx) * (1 / 5.f), float(wz) * (1 / 5.f), seed_ + 85);
            if (cold < 0.f || c.biome == Biome::Volcano) continue;
            int y = std::min(w.ground[i] + 66, kHeight - 2);
            while (y > w.ground[i] && w.v[at(x, y, z)] == 0) --y;
            const BlockState on = w.v[at(x, y, z)];
            if (hasFlag(on, kReplaceable) && !hasFlag(on, kWater | kLava)) { --y; w.v[at(x, y + 1, z)] = 0; if (info(w.v[at(x, y, z)]).shape == Shape::TallCross) { w.v[at(x, y, z)] = 0; --y; } }
            const BlockState base = w.v[at(x, y, z)];
            if (!hasFlag(base, kFullCube) || base == B.ice || (w.slope[i] > 1.5f && y == w.ground[i])) continue;
            const float drift = 0.5f + 0.5f * perlin2(float(wx) * (1 / 9.f), float(wz) * (1 / 9.f), seed_ + 86);
            const int layers = std::clamp(int(cold * 9.f + drift * 3.2f), 0, 5);
            if (w.v[at(x, y + 1, z)] == 0) w.v[at(x, y + 1, z)] = BlockState(B.snowLayer + (hasFlag(base, kLeaves) ? std::min(layers, 1) : layers));
        }
}

void Generator::finish(Work& w, Chunk& chunk) const {
    static const StorePtr air = std::make_shared<PaletteStore>(uint16_t(0));
    for (int s = 0; s < kSections; ++s) {
        const BlockState* raw = &w.v[size_t(s) * PaletteStore::kVolume];
        const bool empty = std::all_of(raw, raw + PaletteStore::kVolume, [](BlockState b) { return b == 0; });
        chunk.blocks[size_t(s)] = empty ? air : std::make_shared<PaletteStore>(raw);
    }
    int highest = kHeight - 1;
    while (highest > 0 && chunk.blocks[size_t(highest >> 5)] == air) highest -= kChunk;
    for (int i = 0; i < 1024; ++i) {
        int y = highest | (kChunk - 1);
        while (y >= 0 && w.v[(size_t(y) << 10) + size_t(i)] == 0) --y;
        chunk.top[size_t(i)] = int16_t(y);
    }
    for (int z = 0; z < 8; ++z)
        for (int x = 0; x < 8; ++x) chunk.biomes[size_t(z * 8 + x)] = w.column(x * 4 + 2, z * 4 + 2).biome;

    auto pack = [](Vec3 c) { return uint32_t(clamp01(c.x) * 255.f) | uint32_t(clamp01(c.y) * 255.f) << 8 | uint32_t(clamp01(c.z) * 255.f) << 16; };
    for (int j = 0; j < 5; ++j)
        for (int i = 0; i < 5; ++i) {
            Vec3 grass, foliage, water;
            for (int k = 0; k < 5; ++k) {   // blend over the surroundings, so that borders between biomes are soft
                const int dx = k == 0 ? 0 : k & 1 ? 6 : -6, dz = k == 0 ? 0 : k & 2 ? 6 : -6;
                const Column c = w.columnAt(i * 8 + dx, j * 8 + dz);
                const BiomeInfo& b = biomeInfo(c.biome);
                grass += grassColour(c.temperature, c.humidity) * b.grassTint;
                foliage += foliageColour(c.temperature, c.humidity) * b.foliageTint;
                water += waterColour(c.temperature, c.humidity);
            }
            const size_t n = size_t(j * 5 + i);
            chunk.tints.grass[n] = pack(grass * 0.2f);
            chunk.tints.foliage[n] = pack(foliage * 0.2f);
            chunk.tints.water[n] = pack(water * 0.2f);
        }
}

}  // namespace bc
