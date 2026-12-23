#include "world/world.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "world/shapes.h"
#include "world/storage.h"
#include "worldgen/generator.h"

namespace bc {

void Chunk::findTops() {
    static thread_local std::vector<uint16_t> raw(PaletteStore::kVolume);
    top.fill(-1);
    int open = kChunk * kChunk;
    for (int s = kSections - 1; s >= 0 && open > 0; --s) {
        const PaletteStore& p = *blocks[size_t(s)];
        if (p.uniform() && p.get(0) == 0) continue;
        p.extract(raw.data());
        for (int y = kChunk - 1; y >= 0 && open > 0; --y)
            for (int i = 0; i < kChunk * kChunk; ++i)
                if (top[size_t(i)] < 0 && raw[size_t(y << 10 | i)] != 0) { top[size_t(i)] = int16_t(s * kChunk + y); --open; }
    }
}

World::World(std::shared_ptr<const Generator> generator, JobSystem& jobs, std::shared_ptr<ChunkStorage> storage)
    : generator_(std::move(generator)), jobs_(jobs), storage_(std::move(storage)) { setRadius(8); }

World::~World() {
    jobs_.clear();
    jobs_.waitIdle();
    saveAll(true);
}

// --- streaming -------------------------------------------------------------------------------------------------------

namespace {
constexpr int kKeep = 4;   // chunks are kept this far beyond the drawing radius
int distance(ChunkPos a, ChunkPos b) { return std::max(std::abs(a.x - b.x), std::abs(a.z - b.z)); }
int squared(float r) { return int(std::ceil(r * r)); }
}  // namespace

void World::setRadius(int chunks) {
    if (chunks == radius_) return;
    radius_ = chunks;
    int size = 32;
    while (size < 2 * (radius_ + kKeep) + 2) size *= 2;
    if (size != grid_) {   // the ring buffer changes its size: move the chunks over
        std::vector<Cell> old = std::exchange(cells_, std::vector<Cell>(size_t(size) * size_t(size)));
        grid_ = size;
        for (Cell& c : old) {
            if (c.stage == Stage::Empty) continue;
            if (distance(c.pos, centre_) > radius_ + kKeep) { save(c); continue; }
            cells_[slot(c.pos)] = std::move(c);
        }
    }
    spiral_.clear();
    const int r = radius_ + 3, outer = squared(float(radius_) + 2.84f);   // and theirs, for the light
    for (int z = -r; z <= r; ++z)
        for (int x = -r; x <= r; ++x) if (x * x + z * z <= outer) spiral_.push_back({x, z});
    std::sort(spiral_.begin(), spiral_.end(), [](ChunkPos a, ChunkPos b) {
        const int da = a.x * a.x + a.z * a.z, db = b.x * b.x + b.z * b.z;
        return da != db ? da < db : a.x != b.x ? a.x < b.x : a.z < b.z;
    });
}

void World::stream(DVec3 viewer) {
    const IVec3 at = viewer.floor();
    const ChunkPos now = ChunkPos::of(at.x, at.z);
    updateLight();
    receive();
    if (!(now == centre_)) {
        centre_ = now;
        for (Cell& c : cells_)
            if (c.stage != Stage::Empty && distance(c.pos, centre_) > radius_ + kKeep) drop(c);
    }
    request();
}

void World::receive() {
    std::vector<Made> made;
    std::vector<Lit> lit;
    {
        std::lock_guard lock(inbox_->mutex);
        made.swap(inbox_->made);
        lit.swap(inbox_->lit);
    }
    for (Made& m : made) {
        --making_;
        Cell& c = cells_[slot(m.pos)];
        if (c.stage != Stage::Loading || !(c.pos == m.pos)) continue;   // out of reach by now
        c.chunk = std::move(m.chunk);
        c.stage = Stage::Blocks;
    }
    for (Lit& l : lit) {
        --lighting_;
        Cell& c = cells_[slot(l.pos)];
        if (c.stage != Stage::Lighting || !(c.pos == l.pos)) continue;
        bool current = true;
        for (int i = 0; i < 9; ++i) {
            const Cell* n = cell(l.pos + ChunkPos{i % 3 - 1, i / 3 - 1});
            if (n && n->version != l.versions[size_t(i)]) current = false;
        }
        if (!current) { c.stage = Stage::Blocks; continue; }   // edited meanwhile: once more
        c.chunk->light = std::move(l.light);
        c.openings = l.openings;
        c.daylit = l.daylit;
        c.dirty = 0xFFFF;
        c.stage = Stage::Lit;
    }
}

void World::request() {
    // Few jobs at a time, so that they are always the ones nearest to where the viewer is now.
    const int limit = jobs_.threadCount() * 3 + 2;
    const int inner = squared(float(radius_) + 1.42f);   // the diagonal neighbours of everything that can be drawn
    for (const ChunkPos o : spiral_) {
        if (making_ >= limit && lighting_ >= limit) break;
        Cell& c = cells_[slot(centre_ + o)];
        const int d2 = o.x * o.x + o.z * o.z;
        if (c.stage == Stage::Empty && making_ < limit) {
            c = Cell{};
            c.pos = centre_ + o;
            c.stage = Stage::Loading;
            ++making_;
            jobs_.submit(float(d2) + 1.f, [pos = c.pos, generator = generator_, storage = storage_, inbox = inbox_] {
                std::unique_ptr<Chunk> made = storage ? storage->load(pos) : nullptr;
                if (!made) made = generator->generate(pos);
                std::lock_guard lock(inbox->mutex);
                inbox->made.push_back({pos, std::move(made)});
            });
        } else if (c.stage == Stage::Blocks && lighting_ < limit && d2 <= inner) startLight(c);
    }
}

void World::startLight(Cell& c) {
    auto around = std::make_shared<std::array<ChunkBlocks, 9>>();
    std::array<uint32_t, 9> versions{};
    for (int i = 0; i < 9; ++i) {
        const Cell* n = cell(c.pos + ChunkPos{i % 3 - 1, i / 3 - 1});
        if (!n || !n->chunk) return;
        for (size_t s = 0; s < kSections; ++s) (*around)[size_t(i)][s] = n->chunk->blocks[s];
        versions[size_t(i)] = n->version;
    }
    c.stage = Stage::Lighting;
    ++lighting_;
    const ChunkPos o{c.pos.x - centre_.x, c.pos.z - centre_.z};
    jobs_.submit(float(o.x * o.x + o.z * o.z), [pos = c.pos, around, versions, inbox = inbox_] {
        Lit l{pos, versions, {}, {}, 0};
        std::array<const ChunkBlocks*, 9> p;
        for (size_t i = 0; i < 9; ++i) p[i] = &(*around)[i];
        l.light = lightChunk(p);
        for (size_t s = 0; s < kSections; ++s) {
            l.openings[s] = findOpenings(*(*around)[4][s]);
            const PaletteStore& light = *l.light[s];
            if (light.palette().empty() || std::any_of(light.palette().begin(), light.palette().end(), [](uint16_t v) { return v >= 0x1000; })) l.daylit = uint16_t(l.daylit | 1 << s);
        }
        std::lock_guard lock(inbox->mutex);
        inbox->lit.push_back(std::move(l));
    });
}

void World::save(Cell& c) {
    if (!c.saveDue || !storage_ || !c.chunk) return;
    auto copy = std::make_shared<Chunk>(*c.chunk);
    for (StorePtr& l : copy->light) l = nullptr;
    storage_->save(std::move(copy), jobs_);
    c.saveDue = false;
}
void World::drop(Cell& c) { save(c); c = Cell{}; }

void World::saveAll(bool wait) {
    for (Cell& c : cells_) save(c);
    if (wait && storage_) storage_->flush();
}

bool World::meshable(ChunkPos p) const {
    for (int i = 0; i < 9; ++i) if (!ready(p + ChunkPos{i % 3 - 1, i / 3 - 1})) return false;
    return true;
}

float World::progress(DVec3 viewer, int radius) const {
    const IVec3 at = viewer.floor();
    const ChunkPos p = ChunkPos::of(at.x, at.z);
    int all = 0, done = 0;
    for (const ChunkPos o : spiral_) {
        if (o.x * o.x + o.z * o.z > radius * radius) continue;
        const Cell* c = cell(p + o);
        all += 2;
        done += c ? c->stage == Stage::Lit ? 2 : c->chunk ? 1 : 0 : 0;
    }
    return all ? float(done) / float(all) : 0.f;
}

World::Counters World::counters() const {
    Counters n;
    for (const Cell& c : cells_) { n.loaded += c.chunk != nullptr; n.lit += c.stage == Stage::Lit; }
    n.pending = making_ + lighting_;
    return n;
}

// --- blocks ----------------------------------------------------------------------------------------------------------

namespace {
// Jobs may still read this section: give the world its own copy before changing it.
PaletteStore& writable(StorePtr& s) {
    if (s.use_count() > 1) s = std::make_shared<PaletteStore>(*s);
    else std::atomic_thread_fence(std::memory_order_acquire);
    return *s;
}
}  // namespace

bool World::setBlock(IVec3 p, BlockState s) {
    Cell* c = inside(p.y) ? cellMut(ChunkPos::of(p.x, p.z)) : nullptr;
    if (!c || !c->chunk) return false;
    Chunk& ch = *c->chunk;
    const int x = p.x & 31, z = p.z & 31, i = PaletteStore::index(x, p.y & 31, z);
    StorePtr& store = ch.blocks[size_t(p.y >> 5)];
    const BlockState before = store->get(i);
    if (before == s) return true;
    writable(store).set(i, s);
    int16_t& top = ch.top[size_t(z * kChunk + x)];
    if (s != 0) top = std::max(top, int16_t(p.y));
    else if (top == p.y) while (top >= 0 && ch.block(x, top, z) == 0) --top;
    ++c->version;
    markModified(p);
    touch(p);
    changes_.push_back({p, before, s});
    const StateInfo &a = info(before), &b = info(s);
    if (a.absorption != b.absorption || a.emission != b.emission) relight_.push_back({p, before, s});
    if ((a.flags ^ b.flags) & kOpaque) c->reopen = uint16_t(c->reopen | 1 << (p.y >> 5));
    return true;
}

void World::markModified(IVec3 p) {
    if (Cell* c = cellMut(ChunkPos::of(p.x, p.z)); c && c->chunk) { c->chunk->modified = true; c->saveDue = true; }
}

void World::touch(IVec3 p) {
    for (int z = (p.z - 1) >> 5; z <= (p.z + 1) >> 5; ++z)
        for (int x = (p.x - 1) >> 5; x <= (p.x + 1) >> 5; ++x)
            if (Cell* c = cellMut({x, z}))
                for (int y = std::max(0, p.y - 1) >> 5; y <= std::min(kHeight - 1, p.y + 1) >> 5; ++y) c->dirty = uint16_t(c->dirty | 1 << y);
}

int World::connections(IVec3 p) const {
    const BlockState s = block(p);
    int c = 0;
    for (int d = 0; d < 4; ++d) if (connectsTo(s, block(p + IVec3{kFacingX[d], 0, kFacingZ[d]}))) c |= 1 << d;
    return c;
}

Container* World::container(IVec3 p, int slotsIfNew) {
    Cell* c = inside(p.y) ? cellMut(ChunkPos::of(p.x, p.z)) : nullptr;
    if (!c || !c->chunk) return nullptr;
    const int i = Chunk::blockIndex(p.x & 31, p.y, p.z & 31);
    const auto it = c->chunk->containers.find(i);
    if (it != c->chunk->containers.end()) return &it->second;
    if (slotsIfNew <= 0) return nullptr;
    Container& box = c->chunk->containers[i];
    box.slots.resize(size_t(slotsIfNew));
    return &box;
}
std::optional<Container> World::removeContainer(IVec3 p) {
    Container* box = container(p);
    if (!box) return std::nullopt;
    std::optional<Container> out = std::move(*box);
    cellMut(ChunkPos::of(p.x, p.z))->chunk->containers.erase(Chunk::blockIndex(p.x & 31, p.y, p.z & 31));
    markModified(p);
    return out;
}

// --- for the renderer ------------------------------------------------------------------------------------------------

MeshInput World::meshInput(ChunkPos p, int section, const MeshOptions& o) const {
    static const auto rock = std::make_shared<const PaletteStore>(B.bedrock), darkness = std::make_shared<const PaletteStore>(uint16_t(0));
    MeshInput in;
    in.options = o;
    in.section = {p.x, section, p.z};
    for (int i = 0; i < 27; ++i) {
        const int s = section + i / 9 - 1;
        if (s < 0) { in.blocks[i] = rock; in.light[i] = darkness; continue; }   // the underside of the world needs no surfaces
        const Cell* c = s >= 0 && s < kSections ? cell({p.x + i % 3 - 1, p.z + i / 3 % 3 - 1}) : nullptr;
        if (!c || !c->chunk) continue;
        in.blocks[i] = c->chunk->blocks[size_t(s)];
        in.light[i] = c->chunk->light[size_t(s)];
    }
    return in;
}

void World::remeshEverything() { for (Cell& c : cells_) c.dirty = 0xFFFF; }

std::optional<World::Hit> World::raycast(DVec3 from, Vec3 dir, float reach, bool liquids) const {
    dir = normalize(dir);
    IVec3 p = from.floor();
    const Vec3 start = from - DVec3{double(p.x), double(p.y), double(p.z)};   // inside the first block
    float next[3], step[3];
    int go[3];
    for (int a = 0; a < 3; ++a) {
        go[a] = dir[a] > 0 ? 1 : -1;
        step[a] = std::fabs(dir[a]) > 1e-9f ? 1.f / std::fabs(dir[a]) : 1e30f;
        next[a] = std::fabs(dir[a]) > 1e-9f ? (dir[a] > 0 ? 1.f - start[a] : start[a]) * step[a] : 1e30f;
    }
    const IVec3 origin = p;
    for (float t = 0; t <= reach;) {
        const BlockState s = block(p);
        if (s != 0) {
            const StateInfo& i = info(s);
            BoxList boxes = i.shape == Shape::Liquid ? BoxList{} : outlineBoxes(s, i.shape == Shape::Fence || i.shape == Shape::Wall || i.shape == Shape::Pane ? connections(p) : 0);
            if (i.shape == Shape::Liquid && liquids && i.meta == 0) boxes.add({0, 0, 0, 16, 14, 16});
            Hit best;
            best.distance = 1e30f;
            const Vec3 o = start - (p - origin).toVec();
            for (const Box& box : boxes) {
                const AABB b = box.aabb();
                float t0 = 0, t1 = reach;
                int face = -1;
                for (int a = 0; a < 3 && t0 <= t1; ++a) {
                    if (std::fabs(dir[a]) < 1e-9f) { if (o[a] < b.min[a] || o[a] > b.max[a]) t0 = 1e30f; continue; }
                    float n = (b.min[a] - o[a]) / dir[a], f = (b.max[a] - o[a]) / dir[a];
                    const bool flip = n > f;
                    if (flip) std::swap(n, f);
                    if (n > t0) { t0 = n; face = a * 2 + (flip ? 1 : 0); }
                    t1 = std::min(t1, f);
                }
                if (t0 <= t1 && t0 < best.distance) best = {p, face < 0 ? 3 : face, t0, s};
            }
            if (best.distance <= reach) return best;
        }
        const int a = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        t = next[a];
        next[a] += step[a];
        (a == 0 ? p.x : a == 1 ? p.y : p.z) += go[a];
    }
    return std::nullopt;
}

void World::collect(IVec3 from, IVec3 to, DVec3 origin, std::vector<AABB>& out) const {
    for (int z = from.z; z <= to.z; ++z)
        for (int x = from.x; x <= to.x; ++x) {
            const Chunk* c = chunkAt(x, z);
            if (!c) continue;
            for (int y = std::max(0, from.y); y <= std::min(kHeight - 1, to.y); ++y) {
                const BlockState s = c->block(x & 31, y, z & 31);
                if (s == 0 || info(s).shape == Shape::Liquid) continue;
                const Shape shape = info(s).shape;
                const bool joins = shape == Shape::Fence || shape == Shape::Wall || shape == Shape::Pane;
                const Vec3 at = DVec3{double(x), double(y), double(z)} - origin;
                for (const Box& b : collisionBoxes(s, joins ? connections({x, y, z}) : 0)) {
                    AABB box = b.aabb().shifted(at);
                    if (shape == Shape::Fence || shape == Shape::Wall) box.max.y = at.y + 1.5f;   // nobody jumps over a fence
                    out.push_back(box);
                }
            }
        }
}

}  // namespace bc
