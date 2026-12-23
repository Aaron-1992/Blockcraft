// The loaded part of the world. It belongs to the main thread; making, lighting and saving chunks runs in jobs, which
// only ever see sections that nobody changes any more (an edit clones a section that is in use elsewhere).
#pragma once
#include <atomic>
#include <bit>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "core/jobs.h"
#include "core/math.h"
#include "world/chunk.h"
#include "world/light.h"
#include "world/mesher.h"

namespace bc {

class Generator;
class ChunkStorage;

struct BlockChange { IVec3 pos; BlockState before, after; };

class World {
public:
    enum class Stage : uint8_t { Empty, Loading, Blocks, Lighting, Lit };
    struct Cell {
        ChunkPos pos;
        Stage stage = Stage::Empty;
        bool saveDue = false;
        uint32_t version = 0;                          // counts edits; light made from an older version is made again
        std::unique_ptr<Chunk> chunk;
        std::array<uint16_t, kSections> openings{};    // see mesher.h
        uint16_t daylit = 0;                           // sections that see the sky, one bit each
        uint16_t dirty = 0;                            // sections whose mesh is out of date
        uint16_t reopen = 0;                           // sections whose openings are
    };

    World(std::shared_ptr<const Generator> generator, JobSystem& jobs, std::shared_ptr<ChunkStorage> storage);
    ~World();

    // --- streaming ---------------------------------------------------------------------------------------------------
    void setRadius(int chunks);                        // chunks around the viewer that can be drawn
    int radius() const { return radius_; }
    void stream(DVec3 viewer);                         // call once per frame
    bool ready(ChunkPos p) const { const Cell* c = cell(p); return c && c->stage == Stage::Lit; }
    bool meshable(ChunkPos p) const;                   // lit, and so are the neighbours
    float progress(DVec3 viewer, int radius) const;    // share of the chunks nearby that are ready
    void saveAll(bool wait);
    int gridSize() const { return grid_; }
    size_t slot(ChunkPos p) const { return size_t((p.z & (grid_ - 1)) * grid_ + (p.x & (grid_ - 1))); }
    const std::vector<Cell>& cells() const { return cells_; }
    const std::vector<ChunkPos>& spiral() const { return spiral_; }   // offsets, nearest first
    const Cell* cell(ChunkPos p) const { const Cell& c = cells_[slot(p)]; return c.stage != Stage::Empty && c.pos == p ? &c : nullptr; }
    ChunkPos centre() const { return centre_; }
    const Generator& generator() const { return *generator_; }
    std::shared_ptr<const Generator> generatorPtr() const { return generator_; }
    struct Counters { int loaded = 0, lit = 0, pending = 0; };
    Counters counters() const;

    // --- blocks ------------------------------------------------------------------------------------------------------
    static bool inside(int y) { return unsigned(y) < unsigned(kHeight); }
    const Chunk* chunkAt(int x, int z) const { const Cell* c = cell(ChunkPos::of(x, z)); return c ? c->chunk.get() : nullptr; }
    BlockState block(IVec3 p) const { const Chunk* c = inside(p.y) ? chunkAt(p.x, p.z) : nullptr; return c ? c->block(p.x & 31, p.y, p.z & 31) : BlockState(0); }
    uint16_t light(IVec3 p) const { const Chunk* c = inside(p.y) ? chunkAt(p.x, p.z) : nullptr; return c ? c->lightAt(p.x & 31, p.y, p.z & 31) : uint16_t(p.y < 0 ? 0 : 0xF000); }
    int top(int x, int z) const { const Chunk* c = chunkAt(x, z); return c ? c->top[size_t((z & 31) * 32 + (x & 31))] : -1; }
    Biome biome(int x, int z) const { const Chunk* c = chunkAt(x, z); return c ? c->biome(x & 31, z & 31) : Biome::Grassland; }
    int connections(IVec3 p) const;                    // for fences and the like
    bool setBlock(IVec3 p, BlockState s);              // false outside the loaded world
    std::vector<BlockChange> takeChanges() { return std::exchange(changes_, {}); }
    void updateLight();                                // after a batch of edits; stream() calls it too

    Container* container(IVec3 p, int slotsIfNew = 0); // slotsIfNew > 0 creates it
    std::optional<Container> removeContainer(IVec3 p);
    void markModified(IVec3 p);

    // --- for the renderer --------------------------------------------------------------------------------------------
    MeshInput meshInput(ChunkPos p, int section, const MeshOptions& o) const;
    void meshed(ChunkPos p, uint16_t sections) { Cell& c = cells_[slot(p)]; if (c.pos == p) c.dirty = uint16_t(c.dirty & ~sections); }
    void remeshEverything();

    // What the crosshair points at. Faces are numbered as in block.h.
    struct Hit { IVec3 pos; int face = 3; float distance = 0; BlockState state = 0; };
    std::optional<Hit> raycast(DVec3 from, Vec3 dir, float reach, bool liquids = false) const;
    // Collision boxes near a volume, relative to `origin`
    void collect(IVec3 from, IVec3 to, DVec3 origin, std::vector<AABB>& out) const;

private:
    struct Made { ChunkPos pos; std::unique_ptr<Chunk> chunk; };
    struct Lit { ChunkPos pos; std::array<uint32_t, 9> versions; ChunkLight light; std::array<uint16_t, kSections> openings; uint16_t daylit; };
    struct Inbox { std::mutex mutex; std::vector<Made> made; std::vector<Lit> lit; };

    Cell* cellMut(ChunkPos p) { return const_cast<Cell*>(std::as_const(*this).cell(p)); }
    void receive();
    void request();
    void startLight(Cell& c);
    void drop(Cell& c);
    void save(Cell& c);
    void touch(IVec3 p);                               // marks the meshes that show this block or its light
    void setLight(IVec3 p, uint16_t v);
    int columnLight(int x, int y, int z) const;

    std::shared_ptr<const Generator> generator_;
    JobSystem& jobs_;
    std::shared_ptr<ChunkStorage> storage_;
    std::shared_ptr<Inbox> inbox_ = std::make_shared<Inbox>();
    std::vector<Cell> cells_;
    std::vector<ChunkPos> spiral_;
    std::vector<BlockChange> changes_, relight_;
    int grid_ = 0, radius_ = 0, making_ = 0, lighting_ = 0;
    ChunkPos centre_;
};

}  // namespace bc
