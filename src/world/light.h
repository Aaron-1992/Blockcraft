// Light spreads through open blocks, one level weaker with every step. Sky and red, green, blue are separate channels.
#pragma once
#include <array>

#include "world/chunk.h"

namespace bc {

using ChunkBlocks = std::array<StoreView, kSections>;
using ChunkLight = std::array<StorePtr, kSections>;

// Lights the middle one of 3 x 3 chunks ((dz + 1) * 3 + dx + 1) from scratch. The result depends on nothing else, so
// chunks can be lit on any thread in any order.
ChunkLight lightChunk(const std::array<const ChunkBlocks*, 9>& around);

// Channel-wise helpers for packed light 0xSRGB
constexpr uint16_t maxLight(uint16_t a, uint16_t b) {
    uint16_t r = 0;
    for (int s = 0; s < 16; s += 4) { const int x = a >> s & 15, y = b >> s & 15; r = uint16_t(r | (x > y ? x : y) << s); }
    return r;
}

}  // namespace bc
