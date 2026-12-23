// All 16 x 16 pictures of blocks, items and creatures in three texture arrays: colour, normal + occlusion + height, and
// the labPBR surface values. tools/textures/core.py describes the files.
#pragma once
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/gl.h"

namespace bc {

class Textures {
public:
    static constexpr int kSize = 16, kLevels = 5;
    using Pixels = std::array<uint8_t, kSize * kSize * 4>;

    bool load();
    // Layers: first the blocks in the order of the registry, then ten cracks from "blocks/destroy_0" on, then the rest by
    // "items/<name>" and "creatures/<name>".
    int layer(const std::string& path) const;
    const Pixels& pixels(int layer) const { return colour_[size_t(layer)]; }
    Vec4 average(int layer) const { return average_[size_t(layer)]; }        // linear; w = alpha
    void bind() const { colourArray_.bind(0); normalArray_.bind(1); surfaceArray_.bind(2); }
    const gl::Texture& colours() const { return colourArray_; }
    int count() const { return int(colour_.size()); }

private:
    std::vector<Pixels> colour_, normal_, surface_;
    std::vector<Vec4> average_;
    std::unordered_map<std::string, int> byPath_;
    gl::Texture colourArray_, normalArray_, surfaceArray_;
};

}  // namespace bc
