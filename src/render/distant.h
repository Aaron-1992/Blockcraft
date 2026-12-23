// The land beyond the loaded chunks, out to the horizon: a quadtree of tiles whose cells grow with the distance. Tiles
// come straight from the terrain functions, so nothing has to be generated or saved for them.
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "core/jobs.h"
#include "render/chunks.h"
#include "render/gl.h"
#include "render/textures.h"
#include "render/view.h"
#include "worldgen/generator.h"

namespace bc {

// Mean colours of blocks, for drawing them from far away.
struct BlockColours {
    struct Entry { Vec4 top, side; Tint topTint = Tint::None, sideTint = Tint::None; };
    std::vector<Entry> byState;
    explicit BlockColours(const Textures& t);
};

struct FarQuad {
    uint32_t place;     // x 7, z 7, face 3, extents 7 + 7: in cells
    uint32_t height;    // top 10, wall height 10, flags 4: 1 water, 2 glows
    uint32_t colour;    // sRGB, roughness
    uint32_t normal;    // x and z of the slope, signed bytes; occlusion; free
};

std::vector<FarQuad> buildFarTile(const Generator& g, const BlockColours& colours, int level, int tx, int tz);

class DistantTerrain {
public:
    static constexpr int kLevels = 6, kCells = 64;   // cells of 2, 4, 8, 16, 32 and 64 blocks
    static constexpr int tileSize(int level) { return kCells * 2 << level; }

    DistantTerrain(JobSystem& jobs, const Textures& textures);
    void setWorld(std::shared_ptr<const Generator> generator);
    void update(const View& view, int nearRadius, int farLimit, float detail, gl::Stream& stream, float fade);   // fade as in ChunkRenderer
    void draw(const View& view, const World& world, const ChunkRenderer& chunks, gl::Stream& stream);
    float progress() const { return wanted_ ? float(present_) / float(wanted_) : 1.f; }

    struct Stats { int tiles = 0, drawn = 0; uint32_t quads = 0; } stats;

private:
    struct Tile { uint32_t offset = 0, quads = 0; uint32_t lastUse = 0; bool ready = false; int low = 0, high = 0; };
    struct Key {
        int level, x, z;
        bool operator==(const Key&) const = default;
    };
    struct KeyHash { size_t operator()(const Key& k) const { return ChunkPosHash{}({k.x * 8 + k.level, k.z}); } };
    struct Done { Key key; std::vector<FarQuad> quads; };
    struct Inbox { std::mutex mutex; std::vector<Done> done; };

    void visit(const Key& k, const View& view);
    Tile* ask(const Key& k, float distance);         // the tile if it is there, otherwise orders it
    float distanceTo(const Key& k, const View& view) const;

    JobSystem& jobs_;
    std::shared_ptr<const BlockColours> colours_;
    std::shared_ptr<const Generator> generator_;
    std::shared_ptr<Inbox> inbox_ = std::make_shared<Inbox>();
    std::unordered_map<Key, Tile, KeyHash> tiles_;
    std::vector<Key> chosen_;
    // Tiles in the picture. When finer ones replace a coarse one, or the other way round, both are drawn for a moment in
    // patterns that complete each other.
    struct Shown { float part = 0; bool leaving = false, chosen = false; };
    std::unordered_map<Key, Shown, KeyHash> shown_;
    struct Order { float priority; Key key; };
    std::vector<Order> orders_;
    std::vector<Done> waiting_;
    QuadArena arena_;
    gl::VertexArray layout_;
    gl::Shader shader_;
    gl::Texture mask_;
    uint32_t maskVersion_ = ~0u, frame_ = 0;
    int nearRadius_ = 0, farLimit_ = 0, inFlight_ = 0, wanted_ = 0, present_ = 0;
    float detail_ = 2.f;
};

}  // namespace bc
