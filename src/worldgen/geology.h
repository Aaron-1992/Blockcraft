// What the ground is made of. Each province has its own pile of rock layers, which is folded and tilted from place to
// place, so cliffs and caves show strata.
#pragma once
#include <array>

#include "world/block.h"
#include "worldgen/terrain.h"

namespace bc {

class Geology {
public:
    enum Province { Sedimentary, Igneous, Metamorphic, Mesa, Karst, Volcanic, kProvinces };
    static constexpr int kLayers = 1024;

    explicit Geology(uint32_t seed);

    struct Column {
        const BlockState* layers;
        int offset;
        BlockState rock(int y) const { return layers[(y + offset) & (kLayers - 1)]; }
    };
    Column column(int x, int z, const bc::Column& c, float karstRegion) const;

    static int rockIndex(BlockState s) { return kIndex(s); }   // which Rock a block is, or -1

private:
    static int kIndex(BlockState s);
    uint32_t seed_;
    std::array<std::array<BlockState, kLayers>, kProvinces> piles_;
};

}  // namespace bc
