#include "render/far_tile.h"

#include <algorithm>
#include <cmath>

#include "core/noise.h"
#include "core/random.h"
#include "worldgen/trees.h"

namespace bc {

BlockColours::BlockColours(const Textures& t) {
    const BlockRegistry& r = BlockRegistry::get();
    byState.resize(size_t(r.stateCount()));
    for (int s = 0; s < r.stateCount(); ++s) {
        const Block& b = r.of(BlockState(s));
        byState[size_t(s)] = {t.average(b.faces[3].texture), t.average(b.faces[5].texture), b.faces[3].tint, b.faces[5].tint};
    }
}

namespace {

constexpr int n = FarTile::kCells, w = n + 2;   // with a border of one cell

Vec3 linear(Vec3 c) { return {std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; }

// Colours are rounded a little, so that equal ground merges into large quads; the shader adds the grain.
uint32_t packColour(Vec3 c, float rough, uint32_t mask = 0xFCFCFC) {
    auto b = [](float v) { return uint32_t(std::pow(clamp01(v), 1.f / 2.2f) * 255.f + 0.5f); };
    return ((b(c.x) | b(c.y) << 8 | b(c.z) << 16) & mask) | uint32_t(rough * 255.f) << 24;
}

struct Crown { int top = 0, foot = 0; Vec3 colour; };   // leaves over a cell; top 0 = none

struct Cell {
    Column c;
    int ground = 0, surface = 0;       // topmost block of the land, and of what lies on it (water)
    Crown wood, islandWood;
    Vec3 topColour, sideColour;
    float rough = 0.9f, slopeX = 0, slopeZ = 0, slope = 0;
    uint32_t flags = 0;
    Geology::Column rocks{};
    int top() const { return std::max(surface, wood.top); }
};

class Builder {
public:
    Builder(const Generator& g, const BlockColours& colours, int level, int tx, int tz)
        : g_(g), terrain_(g.terrain()), colours_(colours), step_(FarTile::step(level)), x0_(tx * FarTile::size(level)), z0_(tz * FarTile::size(level)), cells_(size_t(w * w)),
          snow_(colourOf(B.snow, false, {})) {}

    FarTile run() {
        survey();
        for (int z = -1; z <= n; ++z) for (int x = -1; x <= n; ++x) paint(x, z);
        for (const TreeSpot& t : trees_) crown(t, &Cell::wood);
        for (const TreeSpot& t : islandTrees_) crown(t, &Cell::islandWood);
        tops();
        for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) { walls(x, z, 4); walls(x, z, 5); }   // in the order in which they can be joined
        for (int x = 0; x < n; ++x) for (int z = 0; z < n; ++z) { walls(x, z, 0); walls(x, z, 1); }
        for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) if (cell(x, z).c.hasIsland()) island(x, z);
        FarTile out;
        size_t total = 0;
        for (const auto& s : sides_) total += s.size();
        out.quads.reserve(total);
        for (size_t f = 0; f < 6; ++f) {
            out.start[f] = uint32_t(out.quads.size());
            out.quads.insert(out.quads.end(), sides_[f].begin(), sides_[f].end());
        }
        out.start[6] = uint32_t(out.quads.size());
        return out;
    }

private:
    Cell& cell(int x, int z) { return cells_[size_t((z + 1) * w + x + 1)]; }
    int midX(int x) const { return x0_ + x * step_ + step_ / 2; }
    int midZ(int z) const { return z0_ + z * step_ + step_ / 2; }

    // --- colours

    Vec3 colourOf(BlockState s, bool side, const Column& c) const {
        const BlockColours::Entry& e = colours_.byState[s];
        const Vec4 k = side ? e.side : e.top;
        const Vec3 v{k.x, k.y, k.z};
        const Tint t = side ? e.sideTint : e.topTint;
        if (t == Tint::None) return v;
        const BiomeInfo& b = biomeInfo(c.biome);
        const Vec3 tint = linear(t == Tint::Grass ? grassColour(c.temperature, c.humidity) * b.grassTint : t == Tint::Foliage ? foliageColour(c.temperature, c.humidity) * b.foliageTint : waterColour(c.temperature, c.humidity));
        return v * lerp(Vec3{1, 1, 1}, tint, info(s).shape == Shape::Leaves ? 1.f : k.w);
    }
    // Share of a cell that snow covers.
    float snowOn(const Column& c, float slope) const {
        if (c.biome == Biome::Volcano) return 0;
        const float blur = 0.03f + 0.0026f * slope * float(step_);   // it gets colder uphill
        return smoothstep(-0.5f + blur, -0.5f - blur, c.temperature) * (step_ > 4 ? smoothstep(2.0f, 1.0f, slope) : float(slope < 1.5f));
    }
    Vec3 leavesOf(TreeKind kind, const Column& c, float shade) const {
        const Vec3 v = colourOf(B.wood[treeWood(kind)].leaves, false, c) * shade;
        return lerp(v, snow_, 0.55f * snowOn(c, 0));
    }
    // Mean colour of the layers a wall cuts through.
    Vec3 strata(const Cell& c, int low, int high) const {
        const int k = std::clamp((high - low) / 4, 1, 6);
        Vec3 v{};
        for (int i = 0; i < k; ++i) v = v + colourOf(c.rocks.rock(low + (high - low) * (2 * i + 1) / (2 * k)), true, c.c);
        return v * (1.f / float(k));
    }

    // --- the land

    void survey() {
        for (int bz = -1; bz < n + 1; bz += 11)
            for (int bx = -1; bx < n + 1; bx += 11) {   // rivers are searched for in small blocks
                const int ex = std::min(bx + 11, n + 1), ez = std::min(bz + 11, n + 1), ax = x0_ + bx * step_, az = z0_ + bz * step_, bbx = x0_ + ex * step_, bbz = z0_ + ez * step_;
                const Terrain::Area area(terrain_, ax - 6, az - 6, bbx + 6, bbz + 6);
                bool sky = false;
                for (int z = bz; z < ez; ++z)
                    for (int x = bx; x < ex; ++x) {
                        Cell& c = cell(x, z);
                        c.c = area.at(midX(x), midZ(z));
                        c.ground = c.surface = c.c.ground();
                        sky |= c.c.hasIsland();
                    }
                if (step_ > 8) continue;   // single trees no longer show
                auto inside = [&](const TreeSpot& t) { return treeOutline(t.kind).canopy && t.x >= ax && t.x < bbx && t.z >= az && t.z < bbz; };
                for (int cz = floorDiv(az, Flora::kCell); cz <= floorDiv(bbz - 1, Flora::kCell); ++cz)
                    for (int cx = floorDiv(ax, Flora::kCell); cx <= floorDiv(bbx - 1, Flora::kCell); ++cx) {
                        if (const auto t = g_.flora().tree(area, cx, cz, false); t && inside(*t)) trees_.push_back(*t);
                        if (sky) if (const auto t = g_.flora().islandTree(area, cx, cz); t && inside(*t)) islandTrees_.push_back(*t);
                    }
            }
    }

    void paint(int x, int z) {
        Cell& c = cell(x, z);
        const uint32_t seed = g_.surfaceSeed();
        const int xa = std::max(x - 1, -1), xb = std::min(x + 1, n), za = std::max(z - 1, -1), zb = std::min(z + 1, n), wx = midX(x), wz = midZ(z);
        c.slopeX = (cell(xb, z).c.height - cell(xa, z).c.height) / float((xb - xa) * step_);
        c.slopeZ = (cell(x, zb).c.height - cell(x, za).c.height) / float((zb - za) * step_);
        c.slope = std::max(std::sqrt(c.slopeX * c.slopeX + c.slopeZ * c.slopeZ), c.c.slope * 0.8f);
        c.rocks = g_.geology().column(wx, wz, c.c, terrain_.karstRegion(float(wx), float(wz)));
        if (c.c.wet() && c.c.waterTop < kHeight) return paintWater(c, wx, wz);

        // the ground changes from block to block: larger cells take the mean of four places
        const int side = step_ > 4 ? 2 : 1;
        int glowing = 0;
        for (int k = 0; k < side * side; ++k) {
            const float dx = side == 1 ? 0.f : (float(k & 1) - 0.5f) * 0.5f * float(step_), dz = side == 1 ? 0.f : (float(k >> 1) - 0.5f) * 0.5f * float(step_);
            Column here = c.c;
            here.height += c.slopeX * dx + c.slopeZ * dz;
            const Cover cover = groundCover(here, c.slope, wx + int(dx), wz + int(dz), seed);
            const BlockState top = cover.top ? cover.top : c.rocks.rock(here.ground());
            c.topColour = c.topColour + colourOf(top, false, c.c);
            c.sideColour = c.sideColour + colourOf(top, true, c.c);
            glowing += top == B.magma;
        }
        c.topColour = lerp(c.topColour * (1.f / float(side * side)), snow_, snowOn(c.c, c.slope));
        c.sideColour = c.sideColour * (1.f / float(side * side));
        if (glowing * 2 > side * side) c.flags = 2;
        if (step_ > 8) woodland(c, wx, wz);
    }

    void paintWater(Cell& c, int wx, int wz) {
        c.surface = c.c.waterTop;
        c.slopeX = c.slopeZ = 0;
        if (c.c.lava) { c.flags = 2; c.topColour = c.sideColour = {1.f, 0.30f, 0.04f}; return; }
        const uint32_t seed = g_.surfaceSeed();
        const bool open = c.c.sea && noise::perlin2(float(wx) * (1 / 23.f), float(wz) * (1 / 23.f), seed + 80) + 0.4f * noise::perlin2(float(wx) * (1 / 7.f), float(wz) * (1 / 7.f), seed + 81) <= -0.12f;
        if (c.c.temperature < -0.5f && !open) { c.topColour = c.sideColour = lerp(colourOf(B.ice, false, c.c), snow_, 0.45f); c.rough = 0.25f; return; }
        c.flags = 1;
        c.rough = 0.03f;
        const float deep = clamp01((float(c.c.waterTop) - c.c.height) / 14.f);
        const Vec3 water = linear(waterColour(c.c.temperature, c.c.humidity));
        c.topColour = c.sideColour = lerp(lerp(water, colourOf(B.sand, false, c.c), 0.5f), water * 0.55f, deep);   // the same light-washed water the near mesh shows, so the seam at full detail is invisible
    }

    // Far away single trees no longer show: the canopy lies on the ground where a wood stands.
    void woodland(Cell& c, int wx, int wz) {
        const uint32_t seed = terrain_.seed(), h = hash2(wx, wz, seed + 6);
        const BiomeInfo& b = biomeInfo(c.c.biome);
        if (b.treeMix.empty() || c.slope > 1.35f || c.c.bank < 4.f) return;
        float total = 0;
        for (const auto& [kind, weight] : b.treeMix) total += weight;
        float pick = hashFloat(h) * total;
        TreeKind kind = b.treeMix.front().first;
        for (const auto& [k, weight] : b.treeMix) { kind = k; if ((pick -= weight) < 0) break; }
        const TreeOutline o = treeOutline(kind);
        if (!o.canopy) return;
        const float clearing = noise::fbm2(float(wx) * (1 / 61.f), float(wz) * (1 / 61.f), 2, seed + 313);
        const float share = b.trees * smoothstep(-0.46f, -0.05f, clearing) * float(o.radius * o.radius) * 3.1f / 25.f;
        if (o.height < 5 || hashFloat(mix32(h + 1)) > share * 1.4f) { c.topColour = lerp(c.topColour, colourOf(B.wood[treeWood(kind)].leaves, false, c.c) * 0.7f, std::min(share, 0.6f)); return; }
        c.wood = {c.ground + int(float(o.height) * (0.55f + 0.4f * hashFloat(mix32(h + 2)))), c.ground + 1, leavesOf(kind, c.c, 0.80f + 0.25f * hashFloat(mix32(h + 3)))};
    }

    void crown(const TreeSpot& t, Crown Cell::* where) {
        const TreeOutline o = treeOutline(t.kind);
        const float reach = float(o.radius) + 0.35f * float(step_), lx = (float(t.x - x0_) + 0.5f) / float(step_), lz = (float(t.z - z0_) + 0.5f) / float(step_);
        const int r = int(reach / float(step_)) + 1, mx = ifloor(lx), mz = ifloor(lz);
        const float shade = 0.80f + 0.25f * hashFloat(t.seed);
        if (isLarge(t.kind) && step_ <= 4 && mx >= 0 && mz >= 0 && mx < n && mz < n) {   // a trunk thick enough to be seen
            const int up = int(float(o.height) * o.base) + 3;
            for (const int f : {0, 1, 4, 5}) put(mx, mz, f, 1, 1, t.y + 1 + up, up, 0, packColour(colourOf(B.wood[treeWood(t.kind)].log, true, {}), 0.9f), 0, 0.8f);
        }
        for (int z = std::max(mz - r, -1); z <= std::min(mz + r, n); ++z)
            for (int x = std::max(mx - r, -1); x <= std::min(mx + r, n); ++x) {
                const float dx = (float(x) + 0.5f - lx) * float(step_), dz = (float(z) + 0.5f - lz) * float(step_), d = std::sqrt(dx * dx + dz * dz) / reach;
                if (d > 1.f) continue;
                Cell& c = cell(x, z);
                const int top = t.y + int(float(o.height) * (0.8f + 0.3f * hashFloat(t.seed + 1)) * (1.f - 0.35f * d * d));
                if (top <= std::max(c.surface, (c.*where).top)) continue;
                const int foot = step_ > 4 ? t.y + 1 : std::min(top, t.y + 1 + int(float(o.height) * o.base * (1.f + 0.25f * d)));
                c.*where = {top, foot, leavesOf(t.kind, c.c, shade)};
            }
    }

    // --- surfaces

    void put(int x, int z, int face, int across, int along, int top, int wall, uint32_t flags, uint32_t colour, uint32_t normal, float ao) {
        sides_[size_t(face)].push_back({uint32_t(x) | uint32_t(z) << 7 | uint32_t(face) << 14 | uint32_t(across) << 17 | uint32_t(along) << 24, uint32_t(top) | uint32_t(wall) << 10 | flags << 20, colour, normal | uint32_t(ao * 255.f) << 16});
    }
    // A piece of wall, joined to the one beside it if they look the same.
    void wall(int x, int z, int face, int top, int bottom, uint32_t flags, uint32_t colour, uint32_t normal, float ao) {
        std::vector<FarQuad>& side = sides_[size_t(face)];
        put(x, z, face, 1, 1, top, top - bottom, flags, colour, normal, ao);
        const FarQuad q = side.back();
        const int shift = face >= 4 ? 17 : 24;   // of the length: walls run along x or along z
        for (size_t back = 2; back <= 6 && back <= side.size(); ++back) {
            FarQuad& o = side[side.size() - back];
            if (o.height != q.height || o.colour != q.colour || o.normal != q.normal) continue;
            const uint32_t length = o.place >> shift & 127, next = o.place + (face >= 4 ? length : length << 7);
            if ((next & 0x1FFFF) != (q.place & 0x1FFFF)) continue;
            o.place += 1u << shift;
            side.pop_back();
            return;
        }
    }
    static uint32_t normalOf(const Cell& c) {
        const Vec3 v = normalize(Vec3{-c.slopeX, 1.f, -c.slopeZ});
        auto q = [](float f) { return uint32_t(uint8_t(int8_t(std::lround(f * 12.f) * 10))); };   // coarse, so that flat land merges
        return q(v.x) | q(v.z) << 8;
    }

    // What is seen from above, merged where neighbours look the same.
    void tops() {
        struct Face { uint32_t colour, normal; int top; uint32_t flags; bool operator==(const Face&) const = default; };
        std::vector<Face> faces(size_t(n * n));
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                const Cell& c = cell(x, z);
                const bool leafy = c.wood.top > 0;
                faces[size_t(z * n + x)] = {leafy ? packColour(c.wood.colour, 0.85f) : packColour(c.topColour, c.rough, c.flags & 1 ? 0xF8F8F8 : 0xFCFCFC), normalOf(c), c.top() + 1, leafy ? 0 : c.flags};
                if (c.wood.foot > c.ground + 1) put(x, z, 3, 1, 1, c.surface + 1, 0, 0, packColour(c.topColour * 0.55f, 0.9f), normalOf(c), 0.6f);   // in the shade below the canopy
            }
        std::vector<uint8_t> taken(size_t(n * n), 0);
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                if (taken[size_t(z * n + x)]) continue;
                const Face f = faces[size_t(z * n + x)];
                auto free = [&](int k, int j) { return !taken[size_t(j * n + k)] && faces[size_t(j * n + k)] == f; };
                int across = 1, along = 1;
                while (x + across < n && free(x + across, z)) ++across;
                for (; z + along < n; ++along) {
                    bool same = true;
                    for (int k = 0; k < across && same; ++k) same = free(x + k, z + along);
                    if (!same) break;
                }
                for (int j = 0; j < along; ++j) for (int k = 0; k < across; ++k) taken[size_t((z + j) * n + x + k)] = 1;
                put(x, z, 3, across, along, f.top, 0, f.flags, f.colour, f.normal, 1.f);
            }
    }

    // The wall down to a lower neighbour; at the rim a little further, because the tile next door may be coarser.
    void walls(int x, int z, int f) {
        const Cell& c = cell(x, z);
        const uint32_t normal = normalOf(c);
        const int nx = x + kFaceX[f], nz = z + kFaceZ[f];
        const Cell& o = cell(nx, nz);
        const int hang = nx < 0 || nz < 0 || nx >= n || nz >= n ? step_ * 2 + 2 : 0;
        if (c.wood.top > 0) {   // leaves next to leaves only show where they stand higher
            const int from = o.wood.top > 0 && o.wood.foot <= c.wood.foot ? o.wood.top + 1 : 0, foot = std::max(c.wood.foot, std::max(from, o.surface + 1) - hang);
            if (foot <= c.wood.top) wall(x, z, f, c.wood.top + 1, foot, 0, packColour(c.wood.colour * 0.72f, 0.9f), normal, 0.7f);
        }
        const int top = c.surface + 1, bottom = std::max(o.surface + 1 - hang, 0);
        if (bottom >= top) return;
        if (c.flags & 1) return wall(x, z, f, top, bottom, 1, packColour(c.sideColour, c.rough), normal, 0.8f);
        const int soil = 1 + step_ / 2, band = std::max(8, step_ * 2);   // the shader knows how deep the soil is, too
        if (top - bottom <= soil) return wall(x, z, f, top, bottom, c.flags, packColour(c.sideColour, 0.9f), normal, 0.9f);
        int low = std::max(bottom, top - soil - band);
        const uint32_t upper = packColour(c.sideColour, 0), half = (upper >> 3 & 31) | (upper >> 10 & 63) << 5 | (upper >> 19 & 31) << 11;
        wall(x, z, f, top, low, c.flags | 4, packColour(strata(c, low, top - soil), 0) | half << 24, normal | half >> 8 << 24, 0.87f);
        for (int y = low; y > bottom; y = low) {
            low = std::max(bottom, y - band);
            wall(x, z, f, y, low, 0, packColour(strata(c, low, y), 0.9f), normal, 0.85f);
        }
    }

    // Islands in the sky, with their pond, their trees and the waterfall that drops from them.
    void island(int x, int z) {
        const Cell& c = cell(x, z);
        Column land = c.c;
        land.biome = Biome::Skylands;
        auto topOf = [](const Cell& k) { return ifloor(k.c.islandTop) + 1; };
        auto bottomOf = [](const Cell& k) { return std::max(ifloor(k.c.islandBottom), 1); };
        const int top = topOf(c), bottom = bottomOf(c), pond = c.c.islandWater + 1;
        put(x, z, 3, 1, 1, top, 0, 0, packColour(lerp(colourOf(B.grass, false, land), snow_, snowOn(land, 0)), 0.9f), 0, 1.f);
        put(x, z, 2, 1, 1, bottom, 0, 0, packColour(strata(c, bottom, bottom + 1), 0.9f), 0, 0.6f);
        if (pond > top) put(x, z, 3, 1, 1, pond, 0, 1, packColour(linear(waterColour(land.temperature, land.humidity)), 0.03f), 0, 1.f);
        if (c.islandWood.top > 0) put(x, z, 3, 1, 1, c.islandWood.top + 1, 0, 0, packColour(c.islandWood.colour, 0.85f), 0, 1.f);
        for (const int f : {0, 1, 4, 5}) {
            const Cell& o = cell(x + kFaceX[f], z + kFaceZ[f]);
            const bool goesOn = o.c.hasIsland();
            if (c.islandWood.top > 0) {
                const int foot = std::max(c.islandWood.foot, o.islandWood.top > 0 && o.islandWood.foot <= c.islandWood.foot ? o.islandWood.top + 1 : 0);
                if (foot <= c.islandWood.top) put(x, z, f, 1, 1, c.islandWood.top + 1, c.islandWood.top + 1 - foot, 0, packColour(c.islandWood.colour * 0.72f, 0.9f), 0, 0.7f);
            }
            if (c.c.fallTop >= 0 && o.c.fallTop < 0 && c.c.fallTop > c.surface) put(x, z, f, 1, 1, c.c.fallTop + 1, c.c.fallTop - c.surface, 0, packColour({0.42f, 0.56f, 0.64f}, 0.4f), 0, 1.f);
            auto wall = [&](int high, int low) {
                const int soil = std::max(low, std::min(high, top - 4));
                if (soil < high) put(x, z, f, 1, 1, high, high - soil, 0, packColour(colourOf(B.dirt, true, land), 0.9f), 0, 0.9f);
                const int band = std::max(8, step_ * 2);
                for (int y = soil; y > low; y -= band) { const int down = std::max(low, y - band); put(x, z, f, 1, 1, y, y - down, 0, packColour(strata(c, down, y), 0.9f), 0, 0.8f); }
            };
            if (!goesOn) { wall(top, bottom); continue; }
            wall(top, std::max(topOf(o), bottom));
            wall(std::min(bottomOf(o), top), bottom);
        }
    }

    const Generator& g_;
    const Terrain& terrain_;
    const BlockColours& colours_;
    const int step_, x0_, z0_;
    std::vector<Cell> cells_;
    std::vector<TreeSpot> trees_, islandTrees_;
    std::array<std::vector<FarQuad>, 6> sides_;
    const Vec3 snow_;
};

}  // namespace

FarTile buildFarTile(const Generator& g, const BlockColours& colours, int level, int tx, int tz) { return Builder(g, colours, level, tx, tz).run(); }

}  // namespace bc
