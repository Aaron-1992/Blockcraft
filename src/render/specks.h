// Small things: crumbs, sparks, smoke, rain and snow, and the lines around the block the player looks at.
#pragma once
#include <vector>

#include "render/gl.h"
#include "render/textures.h"
#include "render/view.h"

namespace bc {

class Session;
struct Scene;

class Specks {
public:
    explicit Specks(const Textures& t);
    void collect(const Session& s, const View& view, const Scene& scene, gl::Stream& stream);
    void drawSolid(const Mat4& look) const;                       // into the geometry target
    void drawLines(int height) const;                             // around the block the player looks at
    void drawSoft(const Mat4& look) const;                        // over the finished picture; reads the depth from unit 14

private:
    struct Speck { Vec4 at, colour, light; int32_t look[4]; };    // as speck.vert reads it
    struct Line { Vec4 a, b; };

    gl::VertexArray layout_, lines_;
    gl::Shader solid_, soft_, rain_, line_;
    const Textures* textures_ = nullptr;
    int smokeLayer_ = 0, dropLayer_ = 0;
    gl::Texture roof_;                                            // height of the topmost block, 64 x 64 around the camera
    std::vector<Speck> hard_, puffs_;
    std::vector<Line> edges_;
    size_t hardAt_ = 0, puffsAt_ = 0, edgesAt_ = 0;
    GLuint stream_ = 0;
    float falling_ = 0;                                           // share of the drops that fall
    bool snow_ = false;
    std::vector<uint8_t> cutout_;                                 // by texture: alpha means holes
};

}  // namespace bc
