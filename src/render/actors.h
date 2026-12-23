// Draws whatever is not part of the land: creatures, the player, dropped things, arrows, falling blocks, and what the
// player holds in front of the camera.
#pragma once
#include <vector>

#include "render/models.h"
#include "render/view.h"

namespace bc {

class Session;
class World;

// What the renderer has to know about the person behind the camera.
struct Hands {
    bool visible = false;          // first person
    float swing = 0, equip = 1, pull = 0, walked = 0, bob = 0, sway[2] = {0, 0};
    ItemId item = 0;
};

class Actors {
public:
    explicit Actors(const Textures& t);
    void buildShaders();

    // Collects everything for one frame.
    void begin();
    void addWorld(const Session& s, const View& view, float between, bool showPlayer);
    void addHands(const Hands& h, const Session& s, const View& view, const Mat4& look, float fovY);
    void addCrack(IVec3 pos, BlockState s, float progress, const View& view);
    void upload(gl::Stream& stream);

    void draw() const;                                                    // into the bound geometry target
    void drawCracks() const;
    void drawHands() const;
    void drawShadow(const Mat4& cascade, const gl::Texture& colours) const;

    Models& models() { return models_; }

private:
    struct Instance { Vec4 row[3], light, glow, tint; };                  // as quad.glsl reads it
    struct Piece { uint32_t first, count; bool cutout; Instance in; };
    struct Batch { size_t commands = 0, instances = 0; int solid = 0, cutout = 0; };
    struct Look { Vec4 light, glow, tint{1, 1, 1, 1}; };

    void add(std::vector<Piece>& to, const Model& m, const Mat4& at, const Look& look);
    void addItem(std::vector<Piece>& to, ItemId i, const Mat4& at, Look look);
    void addPlayer(std::vector<Piece>& to, const Session& s, const View& view, float between);
    Batch write(std::vector<Piece>& pieces, gl::Stream& stream);
    void submit(const Batch& b, const gl::Shader& solid, const gl::Shader& cutout) const;

    const Textures& textures_;
    Models models_;
    int crack0_;                                                         // texture layer of the first of ten stages
    gl::VertexArray layout_;
    gl::Shader solid_, cutout_, shadowSolid_, shadowCutout_, crack_;
    std::vector<Piece> bodies_, hidden_, hands_, cracks_;                          // hidden: casts a shadow, but is not seen (the player)
    Batch bodyBatch_, hiddenBatch_, handBatch_, crackBatch_;
    GLuint stream_ = 0;
    Vec3 land_[4] = {{1, 1, 1}, {0.5f, 0.7f, 0.3f}, {0.4f, 0.6f, 0.25f}, {0.3f, 0.5f, 0.8f}};   // colours for Tint, where the camera is
    std::unordered_map<std::string, int> layers_;
    int layer(const char* name);
};

Vec4 lightAt(const World& world, DVec3 p);                               // red, green, blue, sky: smooth between blocks

}  // namespace bc
