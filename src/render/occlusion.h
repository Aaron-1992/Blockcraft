// Leaves out land that is hidden behind other land: the caves below the player, the valley behind the ridge.
//
// What was visible in the last frame is drawn first. Then a box around every piece is held against the depth buffer, and
// pieces that show after all are drawn as well, still in the same frame. So nothing is ever missing, not even when the
// camera jumps, and the processor never waits for the graphics card.
#pragma once
#include <vector>

#include "render/gl.h"

namespace bc {

class Occlusion {
public:
    struct Range { uint32_t first = 0, count = 0; };                    // draws that belong together

    Occlusion();

    // Each frame: pieces and their draws are listed, uploaded, drawn once after showKnown() and once after showNew().
    void begin(size_t pieces, bool enabled);                            // `pieces`: how many numbers are in use for them
    uint32_t box(uint32_t piece, Vec3 low, Vec3 high);                  // relative to the camera; the result goes to draw()
    void draw(uint32_t box, uint32_t firstQuad, uint32_t quads, uint32_t instance, bool late = false);   // late: only after showNew()
    uint32_t size() const { return uint32_t(draws_.size()); }
    void upload(gl::Stream& stream);
    void showKnown() const { choose(0); }
    void showNew() const;
    void submit(Range r) const;                                         // with program, vertex layout and surfaces already bound

private:
    static constexpr uint32_t kAlways = 1u << 31, kLate = 1u << 30;     // in Draw::piece
    struct Draw { gl::DrawCommand command; uint32_t piece; };           // as cull.comp reads it
    struct Box { Vec3 low; uint32_t piece; Vec3 high; uint32_t unused; };

    void choose(int round) const;

    std::vector<Draw> draws_;
    std::vector<Box> boxes_;
    gl::Buffer commands_, visible_;                                     // visible: the last frame in which each piece was
    size_t room_ = 0, pieces_ = 0, boxesAt_ = 0;
    bool enabled_ = true, ready_ = false;
    GLuint stream_ = 0;
    gl::VertexArray none_;
    gl::Shader choose_, test_;
};

}  // namespace bc
