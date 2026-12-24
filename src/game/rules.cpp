#include "game/rules.h"

#include <algorithm>

#include "game/session.h"
#include "world/shapes.h"
#include "worldgen/canvas.h"
#include "worldgen/trees.h"

namespace bc {
namespace {

constexpr IVec3 kUp{0, 1, 0}, kDown{0, -1, 0};
IVec3 side(int face) { return {kFaceX[face], kFaceY[face], kFaceZ[face]}; }
IVec3 ahead(int facing) { return {kFacingX[facing], 0, kFacingZ[facing]}; }
int facingOfFace(int face) { return face == 4 ? 0 : face == 1 ? 1 : face == 5 ? 2 : 3; }
bool isSand(BlockState s) { const BlockState f = blockOf(s).first; return f == B.sand || f == B.redSand || f == B.blackSand; }

}  // namespace

int facingOf(float yaw) { return int(std::floor(yaw / (kPi * 0.5f) + 0.5f)) & 3; }
bool isLog(BlockState s) {
    const BlockState f = blockOf(s).first;
    if (f == B.deadLog) return true;
    for (const auto& w : B.wood) if (f == w.log) return true;
    return false;
}
bool isSoil(BlockState s) {
    const BlockState f = blockOf(s).first;
    return f == B.grass || f == B.dirt || f == B.coarseDirt || f == B.podzol || f == B.mycelium || f == B.mud || f == B.moss || f == B.farmland || f == B.permafrost;
}

// --- what may stand where --------------------------------------------------------------------------------------------

bool Rules::supported(IVec3 p, BlockState s) const {
    const World& w = s_.world;
    const StateInfo& i = info(s);
    const Block& b = blockOf(s);
    const BlockState below = w.block(p + kDown);
    auto firm = [&](IVec3 at) { return hasFlag(w.block(at), kSolid); };
    switch (i.shape) {
        case Shape::Torch: return i.meta == 0 ? firm(p + kDown) : hasFlag(w.block(p + ahead(i.meta - 1)), kFullCube);
        case Shape::Lantern: return i.meta ? w.block(p + kUp) != 0 : firm(p + kDown);
        case Shape::Ladder: return hasFlag(w.block(p + ahead((i.meta + 2) & 3)), kFullCube);
        case Shape::Vine: return hasFlag(w.block(p + ahead((i.meta + 2) & 3)), kFullCube) || blockOf(w.block(p + kUp)).first == b.first;
        case Shape::Cluster: return firm(p + side(opposite(i.meta)));
        case Shape::Spike: return i.meta & 4 ? firm(p + kDown) : firm(p + kUp);
        case Shape::Door: return i.meta & 8 ? blockOf(below).id == b.id : firm(p + kDown);
        case Shape::Bed: return otherHalf(p, s).has_value();
        case Shape::TallCross: return i.meta ? blockOf(below).id == b.id : firm(p + kDown) && blockOf(w.block(p + kUp)).id == b.id;
        case Shape::LilyPad: return hasFlag(below, kWater);
        case Shape::Cactus: return blockOf(below).first == B.cactus || isSand(below) || hasFlag(below, kOpaque);
        case Shape::SeaPlant: return firm(p + kDown) || blockOf(below).id == b.id;
        case Shape::Crop: return blockOf(below).first == B.farmland;
        case Shape::Layer: case Shape::Carpet: return firm(p + kDown);
        case Shape::Cross: case Shape::Fan:
            if (b.first == B.glowVine) return firm(p + kUp) || blockOf(w.block(p + kUp)).first == B.glowVine;
            return firm(p + kDown) || blockOf(below).id == b.id;
        default: return !b.needsSupport || firm(p + kDown) || blockOf(below).id == b.id;
    }
}

std::optional<IVec3> Rules::otherHalf(IVec3 p, BlockState s) const {
    const World& w = s_.world;
    const StateInfo& i = info(s);
    IVec3 q = p;
    if (i.shape == Shape::Door) q = p + (i.meta & 8 ? kDown : kUp);
    if (i.shape == Shape::TallCross) q = p + (i.meta ? kDown : kUp);
    if (i.shape == Shape::Bed) q = p + ahead(i.meta & 4 ? (i.meta + 2) & 3 : i.meta & 3);
    if (q == p || (w.chunkAt(q.x, q.z) && blockOf(w.block(q)).id != blockOf(s).id)) return std::nullopt;
    return q;
}

bool Rules::place(const World::Hit& hit, BlockState block, Vec3 dir, DVec3 eye, float yaw) {
    World& w = s_.world;
    const Block& b = blockOf(block);
    const Vec3 at = eye + dir * hit.distance - DVec3{double(hit.pos.x), double(hit.pos.y), double(hit.pos.z)};
    const int look = facingOf(yaw);
    IVec3 p = hit.pos;
    if (b.shape == Shape::Slab || b.shape == Shape::Layer) {   // onto its own kind: thicker
        const StateInfo& i = info(hit.state);
        if (i.block == b.id) {
            if (b.shape == Shape::Slab && ((i.meta == 0 && hit.face == 3) || (i.meta == 1 && hit.face == 2))) return w.setBlock(p, BlockState(b.first + 2));
            if (b.shape == Shape::Layer && i.meta < 7) return w.setBlock(p, BlockState(hit.state + 1));
        }
    }
    int face = hit.face;
    if (!blockOf(hit.state).replaceable || hit.state == 0) p = p + side(face);
    else face = 3;
    const BlockState there = w.block(p);
    if (!World::inside(p.y) || !w.chunkAt(p.x, p.z)) return false;

    int meta = 0;
    switch (b.shape) {
        case Shape::Slab:
            if (info(there).block == b.id && info(there).meta < 2) return w.setBlock(p, BlockState(b.first + 2));
            meta = face == 2 || (face != 3 && at.y > 0.5f) ? 1 : 0;
            break;
        case Shape::Stairs: meta = look | (face == 2 || (face != 3 && at.y > 0.5f) ? 4 : 0); break;
        case Shape::Trapdoor: meta = look | (face == 2 || (face != 3 && at.y > 0.5f) ? 8 : 0); break;
        case Shape::Door: meta = look; break;
        case Shape::Ladder: case Shape::Vine: if (face == 2 || face == 3) return false; meta = facingOfFace(face); break;
        case Shape::Torch: if (face == 2) return false; meta = face == 3 ? 0 : 1 + facingOfFace(opposite(face)); break;
        case Shape::Lantern: meta = face == 2 ? 1 : 0; break;
        case Shape::Chest: meta = (look + 2) & 3; break;
        case Shape::Bed: meta = look; break;
        case Shape::Cluster: meta = face; break;
        case Shape::Spike: meta = (face == 2 ? 0 : 4) | 1; break;
        case Shape::Leaves: meta = 1; break;   // built by hand: never decays
        case Shape::Cube:
            if (b.orient == Orient::Axis) meta = face < 2 ? 1 : face < 4 ? 0 : 2;
            if (b.orient == Orient::Facing) meta = (look + 2) & 3;
            break;
        default: break;
    }
    const BlockState s = BlockState(b.first + meta);
    if (there != 0 && !blockOf(there).replaceable) return false;
    const bool wet = hasFlag(there, kWater) && info(there).meta == 0;
    if (b.shape == Shape::SeaPlant && !wet) return false;

    const BlockState below = w.block(p + kDown);
    const BlockState ground = blockOf(below).first;
    if (hasFlag(s, kPlant)) {   // more particular than what holds a plant that already grows
        const bool sand = isSand(below) || ground == B.salt || ground == B.ash;
        if (b.shape == Shape::LilyPad) { if (!hasFlag(below, kWater) || there != 0) return false; }
        else if (b.shape == Shape::Crop) { if (ground != B.farmland) return false; }
        else if (b.first == B.cactus) { if (!sand && ground != B.cactus) return false; }
        else if (b.first == B.reeds || b.first == B.bamboo || b.first == B.deadBush || b.first == B.dryGrass) { if (!isSoil(below) && !sand && ground != b.first) return false; }
        else if (b.first == B.redMushroom || b.first == B.brownMushroom || b.first == B.glowcap) { if (!hasFlag(below, kOpaque)) return false; }
        else if (b.shape != Shape::SeaPlant && b.first != B.glowVine && b.first != B.vine && !isSoil(below)) return false;
    }

    std::vector<std::pair<IVec3, BlockState>> parts{{p, s}};
    if (b.shape == Shape::Door) parts.push_back({p + kUp, BlockState(b.first + (meta | 8))});
    if (b.shape == Shape::TallCross) parts.push_back({p + kUp, BlockState(b.first + 1)});
    if (b.shape == Shape::Bed) parts.push_back({p + ahead(look), BlockState(b.first + (meta | 4))});
    for (size_t k = 1; k < parts.size(); ++k) {
        const BlockState t = w.block(parts[k].first);
        if (!World::inside(parts[k].first.y) || (t != 0 && !blockOf(t).replaceable)) return false;
    }
    if (parts.size() == 1 && !supported(p, s)) return false;
    if (parts.size() == 2 && !hasFlag(below, kSolid)) return false;
    for (const auto& [q, state] : parts)
        for (const Box& box : collisionBoxes(state, 0))
            if (s_.occupied(q, box.aabb())) return false;
    for (const auto& [q, state] : parts) w.setBlock(q, state);
    s_.sound({.cue = Cue::Place, .pos = {p.x + 0.5, p.y + 0.5, p.z + 0.5}, .material = b.sound});
    return true;
}

bool Rules::toggle(IVec3 p) {
    World& w = s_.world;
    const BlockState s = w.block(p);
    const StateInfo& i = info(s);
    if (i.shape != Shape::Door && i.shape != Shape::Trapdoor) return false;
    const int change = i.meta & 4 ? -4 : 4;
    w.setBlock(p, BlockState(s + change));
    if (i.shape == Shape::Door) {
        const IVec3 q = p + (i.meta & 8 ? kDown : kUp);
        const BlockState t = w.block(q);
        if (info(t).block == i.block) w.setBlock(q, BlockState(t + change));
    }
    s_.sound({.cue = Cue::Door, .pos = {p.x + 0.5, p.y + 0.5, p.z + 0.5}, .pitch = i.meta & 4 ? 0.9f : 1.05f});
    return true;
}

void Rules::dig(IVec3 p, const Item* tool, bool drops) {
    World& w = s_.world;
    const BlockState s = w.block(p);
    if (s == 0) return;
    const Block& b = blockOf(s);
    const DVec3 mid{p.x + 0.5, p.y + 0.5, p.z + 0.5};
    const std::optional<IVec3> other = otherHalf(p, s);
    if (auto c = w.removeContainer(p)) for (const ItemStack& i : c->slots) s_.drop(i, mid);
    if (drops) for (const ItemStack& i : dropsOf(s, tool, rng_.next())) s_.drop(i, mid);
    s_.particles.crumbs(w, p, s, 26);
    s_.sound({.cue = Cue::Break, .pos = mid, .material = b.sound});
    const bool wet = info(s).shape != Shape::Liquid && hasFlag(s, kWater);
    w.setBlock(p, wet ? B.water : blockOf(s).first == B.ice && drops && hasFlag(w.block(p + kDown), kSolid | kWater) ? B.water : B.air);
    if (other) w.setBlock(*other, 0);
    if (isLog(s)) logGone(p);
}

// --- time passes -----------------------------------------------------------------------------------------------------

void Rules::later(IVec3 p, Task t, int ticks) {
    if (waiting_[size_t(t)].insert(p).second) due_.push({s_.ticks() + ticks, p, t});
}

void Rules::react(IVec3 p) {
    World& w = s_.world;
    const BlockState s = w.block(p);
    if (s == 0) return;
    const StateInfo& i = info(s);
    if (i.flags & (kWater | kLava)) {
        if ((i.flags & kLava) && harden(p)) return;
        later(p, Task::Flow, i.flags & kLava ? 15 : 4);
    }
    if (i.shape == Shape::Liquid) return;
    if (!supported(p, s)) { dig(p, nullptr, true); return; }
    if (blockOf(s).falls && p.y > 0) {
        const BlockState below = w.block(p + kDown);
        if (below == 0 || (hasFlag(below, kReplaceable) && !hasFlag(below, kSolid))) { w.setBlock(p, 0); s_.fall(p, s); }
    }
}

void Rules::tick() {
    World& w = s_.world;
    for (int round = 0; round < 4; ++round) {   // one change leads to the next
        const std::vector<BlockChange> changes = w.takeChanges();
        if (changes.empty()) break;
        for (const BlockChange& c : changes) {
            react(c.pos);
            for (int f = 0; f < 6; ++f) react(c.pos + side(f));
        }
    }
    for (int budget = 400; budget > 0 && !due_.empty() && due_.top().tick <= s_.ticks(); --budget) {
        const Due d = due_.top();
        due_.pop();
        waiting_[size_t(d.task)].erase(d.pos);
        if (!w.chunkAt(d.pos.x, d.pos.z)) continue;
        if (d.task == Task::Flow) flow(d.pos);
        if (d.task == Task::Fell && isLog(w.block(d.pos))) {
            const BlockState s = w.block(d.pos);
            int above = 0;
            while (above < 80 && !hasFlag(w.block(d.pos + IVec3{0, -above - 1, 0}), kSolid)) ++above;
            Vec3 away{float(d.pos.x) + 0.5f - float(s_.player.body.pos.x), 0, float(d.pos.z) + 0.5f - float(s_.player.body.pos.z)};
            if (length(away) < 0.5f) away = Vec3{rng_.range(-1.f, 1.f), 0, rng_.range(-1.f, 1.f)};
            away = normalize(away);
            const float speed = std::min(1.6f + float(above) * 0.4f, 8.f);
            s_.particles.crumbs(w, d.pos, s, 8);
            w.setBlock(d.pos, 0);
            s_.fall(d.pos, s, away * speed + Vec3{0, 1.1f, 0}, true);
        }
        if (d.task == Task::Leaf && info(w.block(d.pos)).shape == Shape::Leaves) {
            if (holdsLeaf(d.pos)) {
                if (++leafTries_[d.pos] < 60) later(d.pos, Task::Leaf, 8);
                continue;
            }
            leafTries_.erase(d.pos);
            const BlockState s = w.block(d.pos);
            for (const ItemStack& i : dropsOf(s, nullptr, rng_.next())) s_.drop(i, {d.pos.x + 0.5, d.pos.y + 0.5, d.pos.z + 0.5});
            s_.particles.crumbs(w, d.pos, s, 6);
            w.setBlock(d.pos, 0);
        }
    }
    // random moments: every block near the player has one about once a minute
    const ChunkPos centre = w.centre();
    for (const ChunkPos o : w.spiral()) {
        if (o.x * o.x + o.z * o.z > 20) break;
        const World::Cell* c = w.cell(centre + o);
        if (!c || c->stage != World::Stage::Lit) continue;
        for (int section = 0; section < kSections; ++section) {
            const PaletteStore& store = *c->chunk->blocks[size_t(section)];
            if (store.uniform()) continue;
            bool alive = store.palette().empty();
            for (const uint16_t v : store.palette()) alive |= hasFlag(v, kRandomTick);
            if (!alive) continue;
            for (int k = 0; k < 24; ++k) {
                const uint32_t r = rng_.next();
                const BlockState s = store.get(int(r & 32767));
                if (hasFlag(s, kRandomTick)) grow({(c->pos.x << 5) + int(r & 31), (section << 5) + int(r >> 10 & 31), (c->pos.z << 5) + int(r >> 5 & 31)}, s);
            }
        }
    }
}

// --- water and lava --------------------------------------------------------------------------------------------------

bool Rules::floodable(BlockState s) const {
    if (s == 0) return true;
    const StateInfo& i = info(s);
    return !(i.flags & (kSolid | kWater | kLava)) && i.shape != Shape::Door && i.shape != Shape::Ladder;
}

void Rules::flood(IVec3 p, BlockState liquid) {
    World& w = s_.world;
    const BlockState there = w.block(p);
    if (there != 0) for (const ItemStack& i : dropsOf(there, nullptr, rng_.next())) s_.drop(i, {p.x + 0.5, p.y + 0.5, p.z + 0.5});
    w.setBlock(p, liquid);
}

bool Rules::harden(IVec3 p) {
    World& w = s_.world;
    const BlockState s = w.block(p);
    for (const int f : {0, 1, 3, 4, 5}) {
        if (!hasFlag(w.block(p + side(f)), kWater)) continue;
        w.setBlock(p, info(s).meta == 0 ? B.obsidian : B.rock[Basalt]);
        const DVec3 at{p.x + 0.5, p.y + 1.0, p.z + 0.5};
        s_.particles.puff(at, {0.85f, 0.85f, 0.87f}, 0.22f, 8, 0.3f, 0.8f);
        s_.sound({.cue = Cue::Fizz, .pos = at});
        return true;
    }
    return false;
}

int Rules::distanceToDrop(IVec3 p, int from, int depth, uint16_t kind) const {
    const World& w = s_.world;
    if (floodable(w.block(p + kDown)) || (hasFlag(w.block(p + kDown), kind))) return 0;
    if (depth == 0) return 9;
    int best = 9;
    for (const int f : {0, 1, 4, 5}) {
        if (f == from) continue;
        const BlockState n = w.block(p + side(f));
        if (floodable(n) || (hasFlag(n, kind) && info(n).meta != 0)) best = std::min(best, 1 + distanceToDrop(p + side(f), opposite(f), depth - 1, kind));
    }
    return best;
}

void Rules::flow(IVec3 p) {
    World& w = s_.world;
    const BlockState s = w.block(p);
    const uint16_t kind = info(s).flags & (kWater | kLava);
    if (!kind) return;
    const BlockState first = kind == kLava ? B.lava : B.water;
    const int step = kind == kLava ? 2 : 1;
    const bool liquid = info(s).shape == Shape::Liquid;
    const int m = liquid ? info(s).meta : 0;
    auto level = [&](BlockState n) { return !hasFlag(n, kind) ? 99 : info(n).shape != Shape::Liquid || info(n).meta >= 8 ? 0 : int(info(n).meta); };
    if (m != 0) {   // is it still fed?
        int want = -1;
        if (hasFlag(w.block(p + kUp), kind)) want = 8;
        else {
            int best = 99, sources = 0;
            for (const int f : {0, 1, 4, 5}) {
                const BlockState n = w.block(p + side(f));
                best = std::min(best, level(n));
                sources += hasFlag(n, kind) && (info(n).shape != Shape::Liquid || info(n).meta == 0);
            }
            const BlockState below = w.block(p + kDown);
            if (kind == kWater && sources >= 2 && (hasFlag(below, kSolid) || (hasFlag(below, kWater) && info(below).meta == 0))) want = 0;
            else if (best + step <= 7) want = best + step;
        }
        if (want != m) { w.setBlock(p, want < 0 ? BlockState(0) : BlockState(first + want)); return; }   // the change wakes the neighbours
    }
    const BlockState below = w.block(p + kDown);
    if (p.y > 0 && floodable(below)) { flood(p + kDown, BlockState(first + 8)); return; }
    if (kind == kWater && hasFlag(below, kLava)) { react(p + kDown); return; }
    if (m != 0 && hasFlag(below, kind)) return;   // it falls into its own kind
    const int next = (m == 8 ? 0 : m) + step;
    if (next > 7) return;
    int distance[6], nearest = 9;
    for (const int f : {0, 1, 4, 5}) {
        const BlockState n = w.block(p + side(f));
        distance[f] = 99;
        const bool thinner = hasFlag(n, kind) && info(n).shape == Shape::Liquid && info(n).meta < 8 && info(n).meta > next;
        if (!floodable(n) && !thinner) continue;
        distance[f] = distanceToDrop(p + side(f), opposite(f), 4, kind);
        nearest = std::min(nearest, distance[f]);
    }
    for (const int f : {0, 1, 4, 5}) if (distance[f] == nearest || (nearest == 9 && distance[f] < 99)) flood(p + side(f), BlockState(first + next));
}

// --- plants ----------------------------------------------------------------------------------------------------------

void Rules::grow(IVec3 p, BlockState s) {
    World& w = s_.world;
    const StateInfo& i = info(s);
    const BlockState first = blockOf(s).first;
    const uint16_t above = w.light(p + kUp), here = w.light(p);
    auto bright = [](uint16_t l) { return std::max({int(l >> 12), int(l >> 8 & 15), int(l >> 4 & 15), int(l & 15)}); };
    if (first == B.grass) {
        if (hasFlag(w.block(p + kUp), kOpaque)) { w.setBlock(p, B.dirt); return; }
        if (bright(above) < 9) return;
        const IVec3 q = p + IVec3{rng_.range(-1, 1), rng_.range(-3, 1), rng_.range(-1, 1)};
        if (w.block(q) == B.dirt && !hasFlag(w.block(q + kUp), kOpaque | kWater | kLava) && bright(w.light(q + kUp)) >= 5) w.setBlock(q, B.grass);
        return;
    }
    if (i.shape == Shape::Crop) { if (i.meta < 7 && bright(here) >= 9 && rng_.chance(0.75f)) w.setBlock(p, BlockState(s + 1)); return; }
    if (first == B.berryBush) { if (i.meta < 2 && bright(here) >= 7 && rng_.chance(0.3f)) w.setBlock(p, BlockState(s + 1)); return; }
    for (int k = 0; k < kWoods; ++k) if (first == B.wood[k].sapling) { if (bright(here) >= 9 && rng_.chance(0.18f)) growSapling(p, Wood(k)); return; }
    if (first == B.reeds || first == B.cactus || first == B.bamboo) {
        const int most = first == B.bamboo ? 12 : 3;
        int below = 1;
        while (below < most && blockOf(w.block({p.x, p.y - below, p.z})).first == first) ++below;
        if (below < most && w.block(p + kUp) == 0 && rng_.chance(first == B.bamboo ? 0.3f : 0.12f)) w.setBlock(p + kUp, first);
    }
}

// The tree of the world generator, built into the loaded chunks it reaches.
bool Rules::growSapling(IVec3 p, Wood wood) {
    World& w = s_.world;
    if (!isSoil(w.block(p + kDown))) return false;
    static constexpr TreeKind kinds[kWoods] = {TreeKind::Oak, TreeKind::Birch, TreeKind::Spruce, TreeKind::Redwood, TreeKind::Mahogany, TreeKind::Acacia, TreeKind::Maple, TreeKind::Cherry, TreeKind::Willow, TreeKind::Palm};
    TreeKind kind = kinds[wood];
    const uint32_t seed = rng_.next();
    if (wood == Oak && seed % 7 == 0) kind = TreeKind::BigOak;
    if (wood == Spruce && seed % 4 == 0) kind = TreeKind::TallSpruce;
    for (int y = 1; y < 6; ++y) if (hasFlag(w.block({p.x, p.y + y, p.z}), kSolid) && info(w.block({p.x, p.y + y, p.z})).shape != Shape::Leaves) return false;
    w.setBlock(p, 0);
    std::vector<BlockState> before(size_t(kHeight) * kChunk * kChunk), after;
    for (int cz = (p.z - kTreeReach) >> 5; cz <= (p.z + kTreeReach) >> 5; ++cz)
        for (int cx = (p.x - kTreeReach) >> 5; cx <= (p.x + kTreeReach) >> 5; ++cx) {
            const World::Cell* c = w.cell({cx, cz});
            if (!c || !c->chunk) continue;
            for (size_t k = 0; k < kSections; ++k) c->chunk->blocks[k]->extract(&before[k * PaletteStore::kVolume]);
            after = before;
            Canvas canvas(after.data(), cx * kChunk, cz * kChunk);
            growTree(canvas, kind, p.x, p.y - 1, p.z, seed);
            for (size_t k = 0; k < after.size(); ++k)
                if (after[k] != before[k]) w.setBlock({cx * kChunk + int(k & 31), int(k >> 10), cz * kChunk + int(k >> 5 & 31)}, after[k]);
        }
    return true;
}

bool Rules::fertilize(IVec3 p) {
    World& w = s_.world;
    const BlockState s = w.block(p), first = blockOf(s).first;
    const StateInfo& i = info(s);
    bool did = false;
    if (i.shape == Shape::Crop && i.meta < 7) did = w.setBlock(p, BlockState(first + std::min(7, i.meta + rng_.range(2, 4))));
    if (first == B.berryBush && i.meta < 2) did = w.setBlock(p, BlockState(s + 1));
    for (int k = 0; k < kWoods; ++k) if (first == B.wood[k].sapling) { did = true; if (rng_.chance(0.45f)) growSapling(p, Wood(k)); }
    if (first == B.grass && w.block(p + kUp) == 0) {
        did = true;
        for (int k = 0; k < 40; ++k) {
            const int x = p.x + rng_.range(-3, 3), z = p.z + rng_.range(-3, 3);
            for (int y = p.y + 2; y > p.y - 3; --y)
                if (w.block({x, y, z}) == B.grass && w.block({x, y + 1, z}) == 0) {
                    w.setBlock({x, y + 1, z}, rng_.chance(0.8f) ? B.shortGrass : B.flower[rng_.range(0, 15)]);
                    break;
                }
        }
    }
    if (did) s_.particles.sparks({p.x + 0.5, p.y + 0.8, p.z + 0.5}, {0.35f, 1.f, 0.35f}, 10, 1.6f);
    return did;
}

// --- felling trees ---------------------------------------------------------------------------------------------------

void Rules::logGone(IVec3 p) {
    World& w = s_.world;
    for (int y = -6; y <= 6; ++y)
        for (int z = -6; z <= 6; ++z)
            for (int x = -6; x <= 6; ++x)
                if (const IVec3 q = p + IVec3{x, y, z}; info(w.block(q)).shape == Shape::Leaves && info(w.block(q)).meta == 0) later(q, Task::Leaf, rng_.range(4, 34));

    // What is left of the trunk comes down when nothing carries it any more - unless it is somebody's log cabin.
    std::vector<IVec3> logs;
    std::unordered_set<IVec3, PosHash> seen{p};
    auto visit = [&](IVec3 from) {
        for (int k = 0; k < 27; ++k) {
            const IVec3 q = from + IVec3{k % 3 - 1, k / 9 - 1, k / 3 % 3 - 1};
            if (isLog(w.block(q)) && seen.insert(q).second) logs.push_back(q);
        }
    };
    visit(p);
    int leaves = 0;
    for (size_t head = 0; head < logs.size(); ++head) {
        if (logs.size() > 1600) return;
        const IVec3 q = logs[head];
        for (int f = 0; f < 6; ++f) {
            const BlockState n = w.block(q + side(f));
            leaves += info(n).shape == Shape::Leaves && info(n).meta == 0;
            if (hasFlag(n, kSolid) && !isLog(n) && info(n).shape != Shape::Leaves) return;   // rests on something
        }
        visit(q);
    }
    if (leaves < 5) return;
    for (const IVec3& l : logs)   // the whole canopy, not only what grew near the cut, lets go as the trunk comes down
        for (int y = -3; y <= 3; ++y)
            for (int z = -3; z <= 3; ++z)
                for (int x = -3; x <= 3; ++x)
                    if (const IVec3 q = l + IVec3{x, y, z}; info(w.block(q)).shape == Shape::Leaves && info(w.block(q)).meta == 0) later(q, Task::Leaf, rng_.range(4, 34));
    if (logs.size() > 3) s_.sound({.cue = Cue::Timber, .pos = {p.x + 0.5, p.y + 2.0, p.z + 0.5}, .volume = 1.6f});
    std::sort(logs.begin(), logs.end(), [](IVec3 a, IVec3 b) { return a.y < b.y; });
    // It topples from the top: the crown goes first and fastest, the stump end last, like a tree going over at the cut.
    const int top = logs.back().y;
    for (size_t i = 0; i < logs.size(); ++i) later(logs[i], Task::Fell, 2 + (top - logs[i].y) + int(i % 3));
}

bool Rules::holdsLeaf(IVec3 p) const {
    const World& w = s_.world;
    std::vector<std::pair<IVec3, int>> queue{{p, 0}};
    std::unordered_set<IVec3, PosHash> seen{p};
    for (size_t head = 0; head < queue.size(); ++head) {
        const auto [q, d] = queue[head];
        for (int k = 0; k < 27; ++k) {   // branches run diagonally as well
            const IVec3 n = q + IVec3{k % 3 - 1, k / 9 - 1, k / 3 % 3 - 1};
            const BlockState s = w.block(n);
            if (isLog(s)) return true;
            if (d < 5 && k != 13 && (k == 4 || k == 10 || k == 12 || k == 14 || k == 16 || k == 22) && info(s).shape == Shape::Leaves && seen.insert(n).second) queue.push_back({n, d + 1});
        }
    }
    return false;
}

// --- explosions ------------------------------------------------------------------------------------------------------

void Rules::explode(DVec3 at, float power) {
    World& w = s_.world;
    const IVec3 c = at.floor();
    const int r = int(power) + 1;
    for (int y = -r; y <= r; ++y)
        for (int z = -r; z <= r; ++z)
            for (int x = -r; x <= r; ++x) {
                const IVec3 p = c + IVec3{x, y, z};
                const BlockState s = w.block(p);
                if (s == 0 || hasFlag(s, kWater | kLava)) continue;
                const float hardness = blockOf(s).hardness, d = length(Vec3{float(x), float(y), float(z)});
                if (hardness < 0 || d + hardness * 0.45f > power * rng_.range(0.75f, 1.1f)) continue;
                if (s == B.tnt) { w.setBlock(p, 0); s_.ignite(p, rng_.range(0.3f, 0.9f)); continue; }
                if (auto box = w.removeContainer(p)) for (const ItemStack& i : box->slots) s_.drop(i, {p.x + 0.5, p.y + 0.5, p.z + 0.5});
                if (rng_.chance(0.35f)) for (const ItemStack& i : dropsOf(s, &itemInfo(item("iron_pickaxe")), rng_.next())) s_.drop(i, {p.x + 0.5, p.y + 0.5, p.z + 0.5});
                if (rng_.chance(0.25f)) s_.particles.crumbs(w, p, s, 4);
                w.setBlock(p, 0);
            }
    s_.particles.puff(at, {0.30f, 0.28f, 0.26f}, 0.9f, 50, power * 0.45f, 0.9f);
    s_.particles.sparks(at, {1.f, 0.55f, 0.15f}, 60, power * 3.f);
    s_.sound({.cue = Cue::Explode, .pos = at, .volume = 3.f});
}

}  // namespace bc
