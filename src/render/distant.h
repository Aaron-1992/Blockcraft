// The land beyond the loaded chunks, out to the horizon: a quadtree of tiles whose cells grow with the distance.
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "core/jobs.h"
#include "render/chunks.h"
#include "render/far_tile.h"
#include "render/gl.h"
#include "render/view.h"

namespace bc {

class DistantTerrain {
public:
    static constexpr int kLevels = 6;   // cells of 2, 4, 8, 16, 32 and 64 blocks

    DistantTerrain(JobSystem& jobs, const Textures& textures);
    void setWorld(std::shared_ptr<const Generator> generator);
    void update(const View& view, int nearRadius, int farLimit, float detail, gl::Stream& stream, float fade);   // fade as in ChunkRenderer
    // `firstPiece`: from which number on the list knows our tiles.
    void collect(const View& view, const World& world, const ChunkRenderer& chunks, size_t firstPiece, Occlusion& list, gl::Stream& stream);
    void draw(const Occlusion& list) const;
    size_t pieces() const { return names_; }
    float progress() const { return wanted_ ? float(present_) / float(wanted_) : 1.f; }

    struct Stats { int tiles = 0; uint32_t quads = 0; } stats;             // quads: in the picture, hidden ones included

private:
    struct Tile { uint32_t offset = 0; std::array<uint32_t, 7> start{}; uint32_t lastUse = 0, name = 0; bool ready = false; int low = 0, high = 0; uint32_t quads() const { return start[6]; } };
    struct Key {
        int level, x, z;
        bool operator==(const Key&) const = default;
    };
    struct KeyHash { size_t operator()(const Key& k) const { return ChunkPosHash{}({k.x * 8 + k.level, k.z}); } };
    struct Done { Key key; FarTile tile; };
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
    uint32_t maskVersion_ = ~0u, frame_ = 0, names_ = 0;      // names: numbers given to tiles so far
    std::vector<uint32_t> freeNames_;
    Occlusion::Range range_;
    GLuint placesIn_ = 0;
    size_t placesAt_ = 0;
    int nearRadius_ = 0, farLimit_ = 0, inFlight_ = 0, wanted_ = 0, present_ = 0;
    float detail_ = 2.f;
};

}  // namespace bc
