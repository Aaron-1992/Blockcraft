// The shapes of single things: blocks out of the world, items (their picture, one texel thick), and the boxes creatures
// are built from. They share one buffer of quads and are made when something first asks for them.
#pragma once
#include <unordered_map>
#include <vector>

#include "render/gl.h"
#include "render/textures.h"
#include "world/item.h"
#include "world/mesher.h"

namespace bc {

struct Model {
    uint32_t solid = 0, solids = 0, cutout = 0, cutouts = 0;   // ranges in the quad buffer
    Vec3 low, high;                                            // extent in blocks
    bool flat = false;                                         // a picture, lying in the plane z = 0.5
    Tint tint = Tint::None;
};

class Models {
public:
    explicit Models(const Textures& t);
    const Model& block(BlockState s, bool whole = true);      // see buildBlockModel()
    const Model& item(ItemId i);
    // Sizes in sixteenths, corner at the origin; `face` is the layer for the front (north) side.
    const Model& box(int w, int h, int d, int layer, int face);
    int picture(ItemId i, Tint& tint) const;                   // texture layer of an item that is a picture, -1 = it is a model
    const gl::Buffer& quads() const { return buffer_; }

private:
    static constexpr uint32_t kRoom = 1u << 17;
    uint32_t append(const std::vector<Quad>& q, size_t from, size_t to);
    void measure(Model& m, const std::vector<Quad>& q) const;
    Model sprite(int layer);

    const Textures& textures_;
    gl::Buffer buffer_;
    uint32_t used_ = 0;
    std::unordered_map<uint32_t, Model> blocks_, items_, sprites_;
    std::unordered_map<uint64_t, Model> boxes_;
};

}  // namespace bc
