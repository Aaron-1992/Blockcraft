// Turns a section into quads for the GPU. Runs in jobs; knows nothing about OpenGL.
#pragma once
#include <array>
#include <vector>

#include "world/chunk.h"

namespace bc {

// Every surface in the world is a parallelogram of eight words; the vertex shader unpacks it (see quad.glsl).
struct Quad {
    uint32_t origin;    // x y z, 10 bits each, sixteenths of a block + 64
    uint32_t u, v;      // edge vectors, 10 bits per axis, sixteenths + 512
    uint32_t material;  // texture 12, u0 5, v0 5, du 10 (+ 512)
    uint32_t style;     // dv 10 (+ 512), ambient occlusion 4 x 2, flip 1, tint 2, vary 2, wave 2, up 1, high 1, twig 1
    uint32_t light0, light1;   // four corners, 0xSRGB each
    uint32_t sink;      // liquids: how far each corner lies below the block's top, 1/128 block, 8 bits each
};
static_assert(sizeof(Quad) == 32);

enum class Wave : uint8_t { None, Leaves, Plant, Liquid };

struct SectionMesh {
    // Solid quads and leaves are sorted by the face they show, so that whole groups facing away can be skipped; then other
    // cut-outs (plants), the twigs around leaves that are only drawn nearby, and blended surfaces (water, ice, glass).
    enum Group { SolidFirst = 0, SolidOther = 6, LeavesFirst = 7, Cutout = 13, Twigs = 14, Blended = 15, kGroups = 16 };
    std::vector<Quad> quads;
    std::array<uint32_t, kGroups + 1> start{};
    std::array<int8_t, 3> low{}, high{};   // the box around everything, in blocks
    bool sunlit = false;                   // light of the sky reaches something in here
    bool empty() const { return quads.empty(); }
};

// Which pairs of a section's six faces are connected through open blocks, one bit per pair. What cannot be reached from
// the camera through such openings is neither drawn nor meshed.
constexpr uint16_t kAllOpen = 0x7FFF;
constexpr int openingBit(int a, int b) { if (a > b) std::swap(a, b); return a * (11 - a) / 2 + b - a - 1; }
constexpr bool connects(uint16_t openings, int a, int b) { return a == b || (openings >> openingBit(a, b) & 1); }
uint16_t findOpenings(const PaletteStore& blocks);

struct MeshOptions { bool bushyLeaves = true; };

// Blocks and light of 3 x 3 x 3 sections: [dy + 1][dz + 1][dx + 1]
struct MeshInput {
    StoreView blocks[27], light[27];
    MeshOptions options;
    IVec3 section;                // for position-dependent details
};

SectionMesh buildMesh(const MeshInput& in);

// The quads of a single block for menus, dropped items and the hand; lit fully. `whole` adds the other half of doors, beds
// and tall plants, `s` being their first state.
SectionMesh buildBlockModel(BlockState s, bool whole);

}  // namespace bc
