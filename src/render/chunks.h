// Keeps the meshes of the world on the GPU, finds out which sections can be seen and draws them with a handful of calls.
#pragma once
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "core/jobs.h"
#include "render/gl.h"
#include "render/view.h"
#include "world/world.h"

namespace bc {

// Hands out pieces of one large GPU buffer.
class QuadArena {
public:
    void create(uint32_t quads, uint32_t stride = sizeof(Quad));
    uint32_t allocate(uint32_t quads);         // grows the buffer when it is full
    void release(uint32_t offset, uint32_t quads);
    void clear();
    GLuint id() const { return buffer_.id(); }
    void bind() const { buffer_.bind(GL_SHADER_STORAGE_BUFFER, 0); }
    uint32_t capacity() const { return capacity_; }
    uint32_t used() const { return used_; }
    static constexpr uint32_t rounded(uint32_t quads) { return (quads + 63) & ~63u; }

private:
    gl::Buffer buffer_;
    std::map<uint32_t, uint32_t> free_;        // offset -> size
    uint32_t capacity_ = 0, used_ = 0, stride_ = 0;
};

class ChunkRenderer {
public:
    explicit ChunkRenderer(JobSystem& jobs);
    ~ChunkRenderer();

    void reset();                                                          // forgets every mesh: another world
    // `fade`: how much further a chunk that appears gets this frame; 1 = at once.
    void update(World& world, const View& view, gl::Stream& stream, bool bushyLeaves, float fade);

    enum class Pass { Solid, Fading, Cutout, Blended };                    // Fading: solid parts of chunks that are only half there
    void draw(Pass pass, const View& view, gl::Stream& stream);
    // Everything that casts a shadow into a sphere of this radius around the camera.
    void drawShadow(Pass pass, const View& view, Vec3 toLight, float radius, gl::Stream& stream);

    float progress() const;                                                // share of the reachable sections that have a mesh
    bool covered(ChunkPos p) const;                                        // drawn by us, so distant terrain can leave it out
    const std::vector<uint8_t>& coverage() const { return shown_; }        // by World::slot(): 0 not there .. 255 completely
    uint32_t coverageVersion() const { return coverageVersion_; }
    int gridSize() const { return grid_; }

    struct Stats { int visible = 0, drawn = 0, waiting = 0; uint32_t quads = 0; size_t bytes = 0; } stats;

private:
    struct Section {
        uint32_t offset = 0, quads = 0;
        std::array<uint32_t, SectionMesh::kGroups + 1> start{};
        uint32_t ticket = 0;                    // of the newest job; older results are dropped
        bool built = false, busy = false;
    };
    struct Done { ChunkPos pos; int section; uint32_t ticket; SectionMesh mesh; };
    struct Inbox { std::mutex mutex; std::vector<Done> done; };
    struct Seen { IVec3 origin; uint32_t index; };                         // origin in blocks

    void follow(World& world);
    void findVisible(const World& world, const View& view);
    void blend(const World& world, const View& view, float fade);
    void startJobs(World& world, bool bushyLeaves);
    void receive(World& world, gl::Stream& stream);
    void release(uint32_t index);
    struct Draw { uint32_t first, quads; IVec3 origin; uint32_t slot; };
    void submit(const std::vector<Draw>& draws, const View& view, gl::Stream& stream);
    uint32_t indexOf(size_t slot, int section) const { return uint32_t(slot) * kSections + uint32_t(section); }

    JobSystem& jobs_;
    std::shared_ptr<Inbox> inbox_ = std::make_shared<Inbox>();
    std::vector<Done> waiting_;                                            // finished, not yet on the GPU
    QuadArena arena_;
    gl::Buffer tints_;
    gl::VertexArray layout_;
    std::vector<Section> sections_;
    std::vector<ChunkPos> owner_;
    std::vector<uint8_t> owned_, covered_, missing_, reached_, shown_;
    std::vector<float> age_;                                               // of a covered chunk, 0..1 while it appears
    std::vector<uint32_t> entries_;                                        // visited faces, with the number of the search
    std::vector<Seen> seen_, near_;                                        // in the picture; reachable at all
    std::vector<uint32_t> wanted_;                                         // meshes to make, most urgent first
    std::vector<Draw> draws_;
    struct Step { int16_t x, y, z; uint8_t entered, travelled; };
    std::vector<Step> queue_;
    int grid_ = 0, inFlight_ = 0;
    uint32_t search_ = 0, coverageVersion_ = 0;
};

}  // namespace bc
