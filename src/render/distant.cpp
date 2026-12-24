#include "render/distant.h"

#include <algorithm>
#include <cmath>

#include "core/noise.h"
#include "core/random.h"
#include "worldgen/trees.h"

namespace bc {

// --- colours ---------------------------------------------------------------------------------------------------------

BlockColours::BlockColours(const Textures& t) {
    const BlockRegistry& r = BlockRegistry::get();
    byState.resize(size_t(r.stateCount()));
    for (int s = 0; s < r.stateCount(); ++s) {
        const Block& b = r.of(BlockState(s));
        byState[size_t(s)] = {t.average(b.faces[3].texture), t.average(b.faces[5].texture), b.faces[3].tint, b.faces[5].tint};
    }
}

namespace {

Vec3 linear(Vec3 c) { return {std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; }
uint32_t packColour(Vec3 c, float rough) {
    auto b = [](float v) { return uint32_t(std::pow(clamp01(v), 1.f / 2.2f) * 255.f + 0.5f); };
    return b(c.x) | b(c.y) << 8 | b(c.z) << 16 | uint32_t(rough * 255.f) << 24;
}

struct Cell {
    Column c;
    int ground = 0, top = 0, foot = 0;   // top includes the canopy, which starts at foot
    Vec3 topColour, sideColour, canopy;
    float rough = 0.9f, slopeX = 0, slopeZ = 0;
    uint32_t flags = 0;
    bool leafy = false;
};

}  // namespace

// --- building a tile (runs in jobs) ----------------------------------------------------------------------------------

std::vector<FarQuad> buildFarTile(const Generator& g, const BlockColours& colours, int level, int tx, int tz) {
    constexpr int n = DistantTerrain::kCells, w = n + 2;
    const int step = 2 << level, size = n * step, x0 = tx * size, z0 = tz * size;
    const Terrain& terrain = g.terrain();
    const uint32_t seed = terrain.seed();
    std::vector<Cell> cells(size_t(w * w));
    auto cell = [&](int x, int z) -> Cell& { return cells[size_t((z + 1) * w + x + 1)]; };
    std::vector<TreeSpot> trees;

    for (int bz = -1; bz < n + 1; bz += 11)
        for (int bx = -1; bx < n + 1; bx += 11) {   // rivers are searched for in small blocks
            const int ex = std::min(bx + 11, n + 1), ez = std::min(bz + 11, n + 1);
            const Terrain::Area area(terrain, x0 + bx * step - 6, z0 + bz * step - 6, x0 + ex * step + 6, z0 + ez * step + 6);
            for (int z = bz; z < ez; ++z)
                for (int x = bx; x < ex; ++x) {
                    Cell& c = cell(x, z);
                    c.c = area.at(x0 + x * step + step / 2, z0 + z * step + step / 2);
                    c.ground = c.top = c.c.ground();
                }
            if (step > 8) continue;
            const int cx0 = floorDiv(x0 + bx * step, Flora::kCell), cx1 = floorDiv(x0 + ex * step - 1, Flora::kCell);
            const int cz0 = floorDiv(z0 + bz * step, Flora::kCell), cz1 = floorDiv(z0 + ez * step - 1, Flora::kCell);
            for (int cz = cz0; cz <= cz1; ++cz)
                for (int cx = cx0; cx <= cx1; ++cx)
                    if (const auto t = g.flora().tree(area, cx, cz, false); t && treeOutline(t->kind).canopy && t->x >= x0 + bx * step && t->x < x0 + ex * step && t->z >= z0 + bz * step && t->z < z0 + ez * step) trees.push_back(*t);
        }

    auto colourOf = [&](BlockState s, bool side, const Column& c) {
        const BlockColours::Entry& e = colours.byState[s];
        const Vec4 k = side ? e.side : e.top;
        Vec3 v{k.x, k.y, k.z};
        const Tint t = side ? e.sideTint : e.topTint;
        if (t == Tint::None) return v;
        const BiomeInfo& b = biomeInfo(c.biome);
        const Vec3 tint = linear(t == Tint::Grass ? grassColour(c.temperature, c.humidity) * b.grassTint : t == Tint::Foliage ? foliageColour(c.temperature, c.humidity) * b.foliageTint : waterColour(c.temperature, c.humidity));
        const float share = info(s).shape == Shape::Leaves ? 1.f : k.w;
        return v * lerp(Vec3{1, 1, 1}, tint, share);
    };
    auto isSnowy = [](const Column& c) { return c.temperature < -0.5f && c.biome != Biome::Volcano; };
    const Vec3 snow = colourOf(B.snow, false, {});

    for (int z = -1; z <= n; ++z)
        for (int x = -1; x <= n; ++x) {
            Cell& c = cell(x, z);
            const int xa = std::max(x - 1, -1), xb = std::min(x + 1, n), za = std::max(z - 1, -1), zb = std::min(z + 1, n);
            c.slopeX = (cell(xb, z).c.height - cell(xa, z).c.height) / float((xb - xa) * step);
            c.slopeZ = (cell(x, zb).c.height - cell(x, za).c.height) / float((zb - za) * step);
            const float slope = std::max(std::sqrt(c.slopeX * c.slopeX + c.slopeZ * c.slopeZ), c.c.slope * 0.8f);
            const int wx = x0 + x * step + step / 2, wz = z0 + z * step + step / 2;
            const float grain = 0.95f + 0.10f * hashFloat(hash2(wx, wz, seed + 5));
            if (c.c.wet() && c.c.waterTop < kHeight) {
                c.top = c.c.waterTop;
                c.slopeX = c.slopeZ = 0;
                if (c.c.lava) { c.flags = 2; c.topColour = c.sideColour = {1.f, 0.30f, 0.04f}; continue; }
                if (c.c.temperature < -0.5f && !(c.c.sea && noise::perlin2(float(wx) * (1 / 23.f), float(wz) * (1 / 23.f), seed + 80) < -0.12f)) { c.topColour = c.sideColour = lerp(colourOf(B.ice, false, c.c), snow, 0.45f); c.rough = 0.25f; continue; }
                c.flags = 1;
                const float deep = clamp01((float(c.c.waterTop) - c.c.height) / 14.f);
                const Vec3 water = linear(waterColour(c.c.temperature, c.c.humidity));
                c.topColour = c.sideColour = lerp(lerp(water, colourOf(B.sand, false, c.c), 0.35f), water * 0.35f, deep);
                c.rough = 0.03f;
                continue;
            }
            const Cover cover = groundCover(c.c, slope, wx, wz, seed);
            const BlockState rock = g.geology().column(wx, wz, c.c, terrain.karstRegion(float(wx), float(wz))).rock(c.ground);
            const BlockState top = cover.top ? cover.top : rock;
            c.topColour = colourOf(top, false, c.c) * grain;
            c.sideColour = colourOf(top, true, c.c) * grain;
            if (top == B.magma) c.flags = 2;
            if (isSnowy(c.c) && slope < 1.5f) c.topColour = lerp(c.topColour, snow, 0.92f);
            if (step > 8) {   // single trees no longer show: raise the ground by the canopy where a wood stands
                const BiomeInfo& b = biomeInfo(c.c.biome);
                if (b.treeMix.empty() || slope > 1.35f || c.c.bank < 4.f) continue;
                const uint32_t h = hash2(wx, wz, seed + 6);
                float total = 0, pick = hashFloat(h);
                for (const auto& [kind, weight] : b.treeMix) total += weight;
                pick *= total;
                TreeKind kind = b.treeMix.front().first;
                for (const auto& [k, weight] : b.treeMix) { kind = k; if ((pick -= weight) < 0) break; }
                const TreeOutline o = treeOutline(kind);
                const float clearing = noise::fbm2(float(wx) * (1 / 61.f), float(wz) * (1 / 61.f), 2, seed + 313);
                const float share = b.trees * smoothstep(-0.46f, -0.05f, clearing) * float(o.radius * o.radius) * 3.1f / 25.f;
                if (!o.canopy || o.height < 5 || hashFloat(mix32(h + 1)) > share * 1.4f) { if (o.canopy) c.topColour = lerp(c.topColour, colourOf(B.wood[treeWood(kind)].leaves, false, c.c) * 0.7f, std::min(share, 0.6f)); continue; }
                c.top = c.ground + int(float(o.height) * (0.55f + 0.4f * hashFloat(mix32(h + 2))));
                c.foot = c.ground + 1;
                c.leafy = true;
                c.canopy = colourOf(B.wood[treeWood(kind)].leaves, false, c.c) * (0.80f + 0.25f * hashFloat(mix32(h + 3)));
                if (isSnowy(c.c)) c.canopy = lerp(c.canopy, snow, 0.55f);
            }
        }
    for (const TreeSpot& t : trees) {
        const TreeOutline o = treeOutline(t.kind);
        const float reach = float(o.radius) + 0.35f * float(step), lx = (float(t.x - x0) + 0.5f) / float(step), lz = (float(t.z - z0) + 0.5f) / float(step);
        const int cells2 = int(reach / float(step)) + 1, mx = ifloor(lx), mz = ifloor(lz);
        const float shade = 0.80f + 0.25f * hashFloat(t.seed);
        for (int z = std::max(mz - cells2, -1); z <= std::min(mz + cells2, n); ++z)
            for (int x = std::max(mx - cells2, -1); x <= std::min(mx + cells2, n); ++x) {
                const float dx = (float(x) + 0.5f - lx) * float(step), dz = (float(z) + 0.5f - lz) * float(step), d = std::sqrt(dx * dx + dz * dz) / reach;
                if (d > 1.f) continue;
                Cell& c = cell(x, z);
                const int top = t.y + int(float(o.height) * (0.8f + 0.3f * hashFloat(t.seed + 1)) * (1.f - 0.35f * d * d));
                if (top <= c.top) continue;
                c.top = top;
                c.foot = step > 4 ? c.ground + 1 : std::min(top, t.y + 1 + int(float(o.height) * o.base * (1.f + 0.25f * d)));
                c.leafy = true;
                c.flags = 0;
                c.canopy = colourOf(B.wood[treeWood(t.kind)].leaves, false, c.c) * shade;
                if (isSnowy(c.c)) c.canopy = lerp(c.canopy, snow, 0.55f);
            }
    }

    std::vector<FarQuad> out;
    out.reserve(size_t(n * n));
    auto normalOf = [](const Cell& c) {
        const Vec3 v = normalize(Vec3{-c.slopeX, 1.f, -c.slopeZ});
        auto q = [](float f) { return uint32_t(uint8_t(int8_t(std::lround(f * 12.f) * 10))); };   // coarse, so that flat land merges
        return q(v.x) | q(v.z) << 8;
    };
    auto put = [&](int x, int z, int face, int across, int along, int top, int wall, uint32_t flags, uint32_t colour, uint32_t normal, float ao) {
        out.push_back({uint32_t(x) | uint32_t(z) << 7 | uint32_t(face) << 14 | uint32_t(across) << 17 | uint32_t(along) << 24, uint32_t(top) | uint32_t(wall) << 10 | flags << 20, colour, normal | uint32_t(ao * 255.f) << 16});
    };

    // tops, merged where neighbours look the same
    struct Face { uint32_t colour, normal; int top; uint32_t flags; bool operator==(const Face&) const = default; };
    std::vector<Face> tops(size_t(n * n));
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const Cell& c = cell(x, z);
            uint32_t colour = packColour(c.leafy ? c.canopy : c.topColour, c.leafy ? 0.85f : c.rough);
            if (c.flags & 1) colour = (colour & 0xFFF8F8F8u) | 0x040404u;
            tops[size_t(z * n + x)] = {colour, normalOf(c), c.top + 1, c.flags};
        }
    std::vector<uint8_t> taken(size_t(n * n), 0);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            if (taken[size_t(z * n + x)]) continue;
            const Face f = tops[size_t(z * n + x)];
            int across = 1, along = 1;
            while (x + across < n && !taken[size_t(z * n + x + across)] && tops[size_t(z * n + x + across)] == f) ++across;
            for (; z + along < n; ++along) {
                bool same = true;
                for (int k = 0; k < across && same; ++k) same = !taken[size_t((z + along) * n + x + k)] && tops[size_t((z + along) * n + x + k)] == f;
                if (!same) break;
            }
            for (int j = 0; j < along; ++j) for (int k = 0; k < across; ++k) taken[size_t((z + j) * n + x + k)] = 1;
            put(x, z, 3, across, along, f.top, 0, f.flags, f.colour, f.normal, 1.f);
        }
    for (int z = 0; z < n; ++z)   // the ground below canopies that do not reach down to it
        for (int x = 0; x < n; ++x)
            if (const Cell& c = cell(x, z); c.leafy && c.foot > c.ground + 1) put(x, z, 3, 1, 1, (c.flags & 1 ? c.c.waterTop : c.ground) + 1, 0, 0, packColour(c.topColour * 0.55f, 0.9f), normalOf(c), 0.6f);

    // walls down to lower neighbours; at the rim a little further, because the tile next door may be coarser
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const Cell& c = cell(x, z);
            for (const int f : {0, 1, 4, 5}) {
                const int nx = x + kFaceX[f], nz = z + kFaceZ[f];
                const Cell& o = cell(nx, nz);
                const bool rim = nx < 0 || nz < 0 || nx >= n || nz >= n;
                int bottom = (o.leafy ? o.ground : o.top) + 1;
                if (o.leafy && c.leafy && o.foot <= c.foot) bottom = o.top + 1;
                if (rim) bottom -= step * 2 + 2;
                int top = c.top + 1;
                if (bottom >= top) continue;
                bottom = std::max(bottom, 0);
                const uint32_t normal = normalOf(c);
                if (c.leafy) {
                    const int foot = std::max(bottom, c.foot);
                    if (foot < top) put(x, z, f, 1, 1, top, top - foot, 0, packColour(c.canopy * 0.72f, 0.9f), normal, 0.7f);
                    top = std::min(top, c.ground + 1);
                    if (o.leafy) bottom = std::min(bottom, o.ground + 1);
                }
                if (bottom >= top) continue;
                if (c.flags & 1) { put(x, z, f, 1, 1, top, top - bottom, 1, packColour(c.sideColour, c.rough), normal, 0.8f); continue; }
                const int soil = std::max(bottom, top - 1 - step / 2);
                put(x, z, f, 1, 1, top, top - soil, c.flags, packColour(c.sideColour, 0.9f), normal, 0.9f);
                if (soil <= bottom) continue;
                const int wx = x0 + x * step + step / 2, wz = z0 + z * step + step / 2, band = std::max(6, step * 2);
                const Geology::Column rocks = g.geology().column(wx, wz, c.c, terrain.karstRegion(float(wx), float(wz)));
                for (int y = soil; y > bottom; y -= band) {
                    const int low = std::max(bottom, y - band);
                    put(x, z, f, 1, 1, y, y - low, 0, packColour(colourOf(rocks.rock((y + low) / 2), true, c.c), 0.9f), normal, 0.85f);
                }
            }
        }

    // islands in the sky
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const Cell& c = cell(x, z);
            if (!c.c.hasIsland()) continue;
            Column land = c.c;
            land.biome = Biome::Skylands;
            const int top = ifloor(c.c.islandTop) + 1, bottom = std::max(ifloor(c.c.islandBottom), 1);
            const uint32_t grass = packColour(colourOf(B.grass, false, land), 0.9f), stone = packColour(colourOf(B.rock[Stone], true, land) * 0.9f, 0.9f);
            put(x, z, 3, 1, 1, top, 0, 0, grass, 0, 1.f);
            put(x, z, 2, 1, 1, bottom, 0, 0, stone, 0, 0.6f);
            for (const int f : {0, 1, 4, 5}) {
                const Cell& o = cell(x + kFaceX[f], z + kFaceZ[f]);
                const int low = o.c.hasIsland() ? ifloor(o.c.islandTop) + 1 : bottom, under = o.c.hasIsland() ? std::max(ifloor(o.c.islandBottom), 1) : top;
                if (low < top) put(x, z, f, 1, 1, top, top - std::max(low, bottom), 0, stone, 0, 0.9f);
                if (o.c.hasIsland() && under > bottom) put(x, z, f, 1, 1, std::min(under, top), std::min(under, top) - bottom, 0, stone, 0, 0.7f);
            }
        }
    return out;
}

// --- choosing and drawing --------------------------------------------------------------------------------------------

DistantTerrain::DistantTerrain(JobSystem& jobs, const Textures& textures) : jobs_(jobs), colours_(std::make_shared<BlockColours>(textures)), shader_("distant.vert", "distant.frag") {
    arena_.create(1u << 19, sizeof(FarQuad));
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    glEnableVertexArrayAttrib(layout_.id(), 0);
    glVertexArrayAttribIFormat(layout_.id(), 0, 4, GL_INT, 0);
    glVertexArrayAttribBinding(layout_.id(), 0, 0);
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
}

void DistantTerrain::setWorld(std::shared_ptr<const Generator> generator) {
    generator_ = std::move(generator);
    inbox_ = std::make_shared<Inbox>();
    waiting_.clear();
    tiles_.clear();
    chosen_.clear();
    shown_.clear();
    arena_.clear();
    maskVersion_ = ~0u;
    inFlight_ = 0;
}

float DistantTerrain::distanceTo(const Key& k, const View& view) const {
    const double size = tileSize(k.level), x = view.eye.x - double(k.x) * size, z = view.eye.z - double(k.z) * size;
    const double dx = std::max({-x, x - size, 0.0}), dz = std::max({-z, z - size, 0.0});
    return float(std::sqrt(dx * dx + dz * dz));
}

DistantTerrain::Tile* DistantTerrain::ask(const Key& k, float distance) {
    ++wanted_;
    const auto [it, isNew] = tiles_.try_emplace(k);
    it->second.lastUse = frame_;
    if (it->second.ready) { ++present_; return &it->second; }
    if (isNew) { tiles_.erase(it); orders_.push_back({float(kLevels - k.level) * 400.f + distance, k}); }
    return nullptr;
}

void DistantTerrain::visit(const Key& k, const View& view) {
    const float distance = distanceTo(k, view);
    if (distance > float(farLimit_)) return;
    const auto size = float(tileSize(k.level));
    // what the loaded chunks will cover anyway needs no fine tiles
    const bool hidden = distance + size * 1.42f < float(nearRadius_);
    if (k.level > 0 && distance < size * detail_ && !(hidden && k.level <= 3)) {
        bool all = true;
        for (int i = 0; i < 4; ++i) {
            const Key child{k.level - 1, k.x * 2 + (i & 1), k.z * 2 + (i >> 1)};
            const float d = distanceTo(child, view);
            if (d <= float(farLimit_) && !ask(child, d)) all = false;
        }
        if (all) {
            for (int i = 0; i < 4; ++i) visit({k.level - 1, k.x * 2 + (i & 1), k.z * 2 + (i >> 1)}, view);
            return;
        }
    }
    if (ask(k, distance)) chosen_.push_back(k);
}

void DistantTerrain::update(const View& view, int nearRadius, int farLimit, float detail, gl::Stream& stream, float fade) {
    if (!generator_) return;
    ++frame_;
    nearRadius_ = nearRadius;
    farLimit_ = farLimit;
    detail_ = detail;
    {
        std::lock_guard lock(inbox_->mutex);
        inFlight_ -= int(inbox_->done.size());
        for (Done& d : inbox_->done) waiting_.push_back(std::move(d));
        inbox_->done.clear();
    }
    size_t taken = 0;
    for (; taken < waiting_.size(); ++taken) {
        const Done& d = waiting_[taken];
        Tile& t = tiles_[d.key];
        const auto n = uint32_t(d.quads.size());
        const size_t bytes = size_t(n) * sizeof(FarQuad);
        if (n) {
            const auto slice = stream.left() > bytes + (3u << 20) ? stream.take(bytes) : gl::Stream::Slice{nullptr, 0};
            if (!slice.data) { if (taken > 0) break; t.offset = arena_.allocate(n); glNamedBufferSubData(arena_.id(), GLintptr(size_t(t.offset) * sizeof(FarQuad)), GLsizeiptr(bytes), d.quads.data()); }
            else {
                t.offset = arena_.allocate(n);
                std::memcpy(slice.data, d.quads.data(), bytes);
                glCopyNamedBufferSubData(stream.id(), arena_.id(), GLintptr(slice.offset), GLintptr(size_t(t.offset) * sizeof(FarQuad)), GLsizeiptr(bytes));
            }
        }
        t.quads = n;
        t.ready = true;
        t.lastUse = frame_;
        t.low = kHeight;
        t.high = 0;
        for (const FarQuad& q : d.quads) { const int top = int(q.height & 1023), wall = int(q.height >> 10 & 1023); t.high = std::max(t.high, top); t.low = std::min(t.low, top - wall); }
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + std::ptrdiff_t(taken));

    chosen_.clear();
    orders_.clear();
    wanted_ = present_ = 0;
    const int size = tileSize(kLevels - 1), cx = floorDiv(view.block.x, size), cz = floorDiv(view.block.z, size), reach = farLimit / size + 1;
    if (farLimit > nearRadius) for (int z = -reach; z <= reach; ++z) for (int x = -reach; x <= reach; ++x) visit({kLevels - 1, cx + x, cz + z}, view);

    for (auto& [key, s] : shown_) s.chosen = false;
    for (const Key& k : chosen_) {
        const auto [it, isNew] = shown_.try_emplace(k);
        it->second.chosen = true;
        if (it->second.leaving) it->second = {1.f - it->second.part, false, true};
    }
    for (auto it = shown_.begin(); it != shown_.end();) {
        Shown& s = it->second;
        if (!s.chosen && !s.leaving) s = {1.f - s.part, true, false};
        s.part = std::min(1.f, s.part + fade);
        if (s.leaving && s.part >= 1.f) { it = shown_.erase(it); continue; }
        tiles_[it->first].lastUse = frame_;
        ++it;
    }

    std::sort(orders_.begin(), orders_.end(), [](const Order& a, const Order& b) { return a.priority < b.priority; });
    const int limit = jobs_.threadCount() * 2 + 1;
    for (const Order& o : orders_) {
        if (inFlight_ >= limit) break;
        if (tiles_.contains(o.key)) continue;
        tiles_[o.key].lastUse = frame_;
        ++inFlight_;
        jobs_.submit(30.f + o.priority * 0.05f, [key = o.key, generator = generator_, colours = colours_, inbox = inbox_] {
            Done d{key, buildFarTile(*generator, *colours, key.level, key.x, key.z)};
            std::lock_guard lock(inbox->mutex);
            inbox->done.push_back(std::move(d));
        });
    }
    if (frame_ % 64 == 0)   // forget what has not been drawn for a while
        for (auto it = tiles_.begin(); it != tiles_.end();) {
            if (it->second.ready && frame_ - it->second.lastUse > 600) { arena_.release(it->second.offset, it->second.quads); it = tiles_.erase(it); }
            else ++it;
        }
    stats.tiles = int(tiles_.size());
}

void DistantTerrain::draw(const View& view, const World& world, const ChunkRenderer& chunks, gl::Stream& stream) {
    stats.drawn = 0;
    stats.quads = 0;
    if (shown_.empty()) return;
    const int grid = chunks.gridSize();
    if (grid && maskVersion_ != chunks.coverageVersion()) {
        if (mask_.width != grid) mask_.make2D(GL_R8UI, grid, grid, 1, GL_NEAREST, GL_REPEAT);
        glTextureSubImage2D(mask_.id(), 0, 0, 0, grid, grid, GL_RED_INTEGER, GL_UNSIGNED_BYTE, chunks.coverage().data());
        maskVersion_ = chunks.coverageVersion();
    }
    std::vector<gl::DrawCommand> commands;
    std::vector<std::array<int32_t, 4>> origins;
    for (const auto& [k, s] : shown_) {
        const Tile& t = tiles_[k];
        const int size = tileSize(k.level);
        const Vec3 lo = view.relative(k.x * size, t.low, k.z * size), hi = lo + Vec3{float(size), float(t.high - t.low), float(size)};
        if (!t.quads || !view.sees(lo, hi)) continue;
        if (distanceTo(k, view) < float(nearRadius_)) {   // nothing to see where all chunks are there
            bool open = false;
            for (int z = k.z * size >> 5; z <= ((k.z + 1) * size - 1) >> 5 && !open; ++z)
                for (int x = k.x * size >> 5; x <= ((k.x + 1) * size - 1) >> 5 && !open; ++x) open = !chunks.covered({x, z});
            if (!open) continue;
        }
        for (uint32_t from = 0; from < t.quads; from += gl::kQuadsPerDraw) {
            const uint32_t count = std::min(t.quads - from, gl::kQuadsPerDraw);
            commands.push_back({count * 6, 1, 0, int32_t((t.offset + from) * 4), uint32_t(origins.size())});
            stats.quads += count;
        }
        origins.push_back({k.x * size - view.block.x, -view.block.y, k.z * size - view.block.z, 2 << k.level | int(s.part * 255.f) << 8 | int(s.leaving) << 16});
        ++stats.drawn;
    }
    if (commands.empty()) return;
    const size_t at = stream.write(commands.data(), commands.size(), 4), from = stream.write(origins.data(), origins.size(), 16);
    if (at == SIZE_MAX || from == SIZE_MAX) return;
    shader_.use();
    if (grid) mask_.bind(12);
    glProgramUniform4i(shader_.id(), glGetUniformLocation(shader_.id(), "uGrid"), world.centre().x, world.centre().z, grid, grid / 2);
    arena_.bind();
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, stream.id(), GLintptr(from), 16);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, stream.id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(at), GLsizei(commands.size()), 0);
}

}  // namespace bc
