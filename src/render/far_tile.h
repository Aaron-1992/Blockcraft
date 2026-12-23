// One tile of distant land: shape and colours come straight from the terrain functions, so nothing has to be generated
// or saved for it.
#pragma once
#include <array>
#include <vector>

#include "render/textures.h"
#include "worldgen/generator.h"

namespace bc {

// Mean colours of blocks, for drawing them from far away.
struct BlockColours {
    struct Entry { Vec4 top, side; Tint topTint = Tint::None, sideTint = Tint::None; };
    std::vector<Entry> byState;
    explicit BlockColours(const Textures& t);
};

struct FarQuad {
    uint32_t place;     // x 7, z 7, face 3, extents along x and z 7 + 7: in cells
    uint32_t height;    // top 10, wall height 10, flags 4: 1 water, 2 glows, 4 a wall with soil on top
    uint32_t colour;    // sRGB, roughness; with soil: roughness is the first half of its colour
    uint32_t normal;    // x and z of the slope, signed bytes; occlusion; second half of the colour of the soil (5 6 5)
};

struct FarTile {
    static constexpr int kCells = 64;
    static constexpr int step(int level) { return 2 << level; }          // blocks per cell
    static constexpr int size(int level) { return kCells * step(level); }

    std::vector<FarQuad> quads;           // sorted by the side they show, so that those facing away can be left out
    std::array<uint32_t, 7> start{};      // where each side begins, and the end
};

FarTile buildFarTile(const Generator& g, const BlockColours& colours, int level, int tx, int tz);

}  // namespace bc
