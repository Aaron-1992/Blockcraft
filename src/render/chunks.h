// Keeps the meshes of the world on the GPU, finds out which sections can be seen and draws them with a handful of calls.
#pragma once
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "core/jobs.h"
#include "render/gl.h"
#include "render/occlusion.h"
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
    struct Seen { IVec3 origin; uint32_t index; };                         // a section; origin in blocks

public:
    explicit ChunkRenderer(JobSystem& jobs);
    ~ChunkRenderer();

    void reset();                                                          // forgets every mesh: another world
    // `fade`: how much further a chunk that appears gets this frame; 1 = at once.
    void update(World& world, const View& view, gl::Stream& stream, bool bushyLeaves, float fade);

    // Fading: solid parts of chunks that are only half there. Canopy: leaves so far away that nobody sees through them.
    enum class Pass { Solid, Fading, Canopy, Cutout, Blended };
    void collect(const View& view, Occlusion& list, gl::Stream& stream);   // puts all that is in the picture on the list ...
    void draw(Pass pass, const Occlusion& list) const;                     // ... and draws one part of it
    size_t pieces() const { return sections_.size(); }                     // numbers it uses there

    // What casts a shadow into a sphere around the camera. Drawing goes on where it stopped, so that large maps can be spread
    // over several frames. Canopy: everything solid, and leaves as if they had no holes; Cutout: leaves, twigs and plants.
    struct Casters { std::vector<Seen> sections; size_t next = 0; uint32_t quads = 0; bool done() const { return next >= sections.size(); } };
    void findCasters(Casters& out, const View& view, Vec3 toLight, float radius) const;
    void drawShadow(Pass pass, Casters& casters, const View& view, Vec3 toLight, uint32_t atMost, gl::Stream& stream);

    float progress() const;                                                // share of the reachable sections that have a mesh
    bool covered(ChunkPos p) const;                                        // drawn by us, so distant terrain can leave it out
    const std::vector<uint8_t>& coverage() const { return shown_; }        // by World::slot(): 0 not there .. 255 completely
    uint32_t coverageVersion() const { return coverageVersion_; }
    uint32_t meshVersion() const { return meshVersion_; }                  // grows whenever a mesh changes
    // Has anything changed since then that casts a shadow into this sphere?
    bool changedSince(uint32_t version, const View& view, Vec3 toLight, float radius) const;
    int gridSize() const { return grid_; }

    struct Stats { int visible = 0, waiting = 0; uint32_t quads = 0; size_t bytes = 0; } stats;   // quads: in the picture, hidden ones included

private:
    struct Section {
        uint32_t offset = 0, quads = 0;
        std::array<uint32_t, SectionMesh::kGroups + 1> start{};
        std::array<int8_t, 3> low{}, high{};    // the box around it, in blocks
        uint32_t ticket = 0;                    // of the newest job; older results are dropped
        bool built = false, busy = false, sunlit = false;
    };
    struct Done { ChunkPos pos; int section; uint32_t ticket; SectionMesh mesh; };
    struct Inbox { std::mutex mutex; std::vector<Done> done; };

    void follow(World& world);
    void findVisible(const World& world, const View& view);
    void blend(const World& world, const View& view, float fade);
    void startJobs(World& world, bool bushyLeaves);
    void receive(World& world, gl::Stream& stream);
    void release(uint32_t index);
    // Calls add(from, to) for the groups from `first` on for which `shows` is set; neighbouring ones become one range.
    template <class F> static void eachSide(const Section& s, size_t first, const bool* shows, size_t count, F&& add);
    std::array<int32_t, 4> placeOf(const Seen& e, const View& view) const;   // as quad.glsl reads it
    void bind(GLuint places, size_t offset) const;
    uint32_t indexOf(size_t slot, int section) const { return uint32_t(slot) * kSections + uint32_t(section); }
    void noteChange(IVec3 origin);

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
    struct Change { uint32_t version; IVec3 origin; };
    std::deque<Change> changes_;                                           // of the last few hundred versions
    std::vector<std::array<int32_t, 4>> places_;                           // of the sections being drawn
    std::vector<gl::DrawCommand> casts_;
    std::array<Occlusion::Range, 5> ranges_;                               // of each pass
    GLuint placesIn_ = 0;
    size_t placesAt_ = 0;
    struct Step { int16_t x, y, z; uint8_t entered, travelled; };
    std::vector<Step> queue_;
    int grid_ = 0, inFlight_ = 0;
    uint32_t search_ = 0, coverageVersion_ = 0, meshVersion_ = 0;
};

}  // namespace bc
