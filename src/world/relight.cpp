// Light after an edit: first everything that may have come from the changed blocks goes dark, then the light around the
// gap flows back in. Touches only the blocks whose light really changes, and gives the same result as lightChunk().
#include <algorithm>

#include "world/world.h"

namespace bc {
namespace {

struct Spot { IVec3 pos; int level; };

int channel(uint16_t light, int c) { return light >> (c * 4) & 15; }                 // 3 = sky, 2 1 0 = red green blue
uint16_t with(uint16_t light, int c, int v) { return uint16_t((light & ~(15 << (c * 4))) | v << (c * 4)); }

}  // namespace

// What daylight falling straight down reaches; the rest of the light underground comes in sideways.
int World::columnLight(int x, int y, int z) const {
    const Chunk* c = chunkAt(x, z);
    if (!c) return 0;
    int level = 15;
    for (int h = c->top[size_t((z & 31) * 32 + (x & 31))]; h >= y && level > 0; --h) level -= info(c->block(x & 31, h, z & 31)).absorption;
    return std::max(level, 0);
}

void World::setLight(IVec3 p, uint16_t v) {
    Cell* c = cellMut(ChunkPos::of(p.x, p.z));
    if (!c || c->stage != Stage::Lit) return;
    StorePtr& s = c->chunk->light[size_t(p.y >> 5)];
    if (s.use_count() > 1) s = std::make_shared<PaletteStore>(*s);
    else std::atomic_thread_fence(std::memory_order_acquire);
    s->set(PaletteStore::index(p.x & 31, p.y & 31, p.z & 31), v);
    if (v >= 0x1000) c->daylit = uint16_t(c->daylit | 1 << (p.y >> 5));
    touch(p);
}

void World::updateLight() {
    for (Cell& c : cells_)
        for (; c.reopen; c.reopen = uint16_t(c.reopen & (c.reopen - 1))) {
            const auto s = size_t(std::countr_zero(c.reopen));
            if (c.chunk) c.openings[s] = findOpenings(*c.chunk->blocks[s]);
        }
    if (relight_.empty()) return;
    std::vector<BlockChange> edits = std::exchange(relight_, {});
    std::erase_if(edits, [this](const BlockChange& e) { return !ready(ChunkPos::of(e.pos.x, e.pos.z)); });   // its light is still being made
    std::stable_sort(edits.begin(), edits.end(), [](const BlockChange& a, const BlockChange& b) {
        return a.pos.x != b.pos.x ? a.pos.x < b.pos.x : a.pos.z != b.pos.z ? a.pos.z < b.pos.z : a.pos.y > b.pos.y;
    });

    std::vector<Spot> dark, bright;
    auto lit = [this](IVec3 p) { return inside(p.y) && ready(ChunkPos::of(p.x, p.z)); };
    for (int c = 0; c < 4; ++c) {
        const bool sky = c == 3;
        auto source = [&](IVec3 p) { return sky ? columnLight(p.x, p.y, p.z) : info(block(p)).emission >> (c * 4) & 15; };
        auto put = [&](IVec3 p, int v) { setLight(p, with(light(p), c, v)); };
        dark.clear();
        bright.clear();
        auto extinguish = [&](IVec3 p, int was) {   // leaves only what the block gets by itself
            const int own = source(p);
            if (was != own) put(p, own);
            if (was > 0) dark.push_back({p, was});
            if (own > 0) bright.push_back({p, own});
        };
        for (size_t i = 0; i < edits.size();) {
            const IVec3 at = edits[i].pos;
            size_t end = i;
            while (end < edits.size() && edits[end].pos.x == at.x && edits[end].pos.z == at.z) ++end;
            for (size_t k = i; k < end; ++k) {
                const IVec3 p = edits[k].pos;
                extinguish(p, channel(light(p), c));
                for (int f = 0; f < 6; ++f)
                    if (const IVec3 n = p + IVec3{kFaceX[f], kFaceY[f], kFaceZ[f]}; lit(n))
                        if (const int l = channel(light(n), c); l > 0) bright.push_back({n, l});
            }
            if (sky) {   // below the topmost edit the column may have become darker or lighter all the way down
                const int lowest = edits[end - 1].pos.y;
                int now = columnLight(at.x, at.y + 1, at.z), before = now;
                size_t k = i;
                for (int y = at.y; y >= 0; --y) {
                    const IVec3 p{at.x, y, at.z};
                    int a = info(block(p)).absorption, b = a;
                    if (k < end && edits[k].pos.y == y) {
                        b = info(edits[k].before).absorption;
                        while (k < end && edits[k].pos.y == y) ++k;
                    }
                    now = std::max(0, now - a);
                    before = std::max(0, before - b);
                    if (now == before) { if (y < lowest) break; continue; }
                    const int l = channel(light(p), 3);
                    if (now < before) extinguish(p, l);
                    else if (now > l) { put(p, now); bright.push_back({p, now}); }
                }
            }
            i = end;
        }
        for (size_t i = 0; i < dark.size(); ++i) {
            const Spot d = dark[i];
            for (int f = 0; f < 6; ++f) {
                const IVec3 n = d.pos + IVec3{kFaceX[f], kFaceY[f], kFaceZ[f]};
                if (!lit(n)) continue;
                const int l = channel(light(n), c);
                if (l == 0) continue;
                if (l < d.level) {   // it may have come from here
                    const int own = source(n);
                    if (own >= l) { bright.push_back({n, l}); continue; }
                    put(n, own);
                    dark.push_back({n, l});
                    if (own > 0) bright.push_back({n, own});
                } else bright.push_back({n, l});
            }
        }
        for (size_t i = 0; i < bright.size(); ++i) {
            const Spot b = bright[i];
            const int here = channel(light(b.pos), c);
            if (here != b.level || here <= 1) continue;   // outdated entry
            for (int f = 0; f < 6; ++f) {
                const IVec3 n = b.pos + IVec3{kFaceX[f], kFaceY[f], kFaceZ[f]};
                if (!lit(n)) continue;
                const int l = here - std::max(1, int(info(block(n)).absorption));
                if (l <= 0 || l <= channel(light(n), c)) continue;
                put(n, l);
                bright.push_back({n, l});
            }
        }
    }
}

}  // namespace bc
