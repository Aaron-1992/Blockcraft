// Decides what grows where. Answers depend only on position, so neighbouring chunks agree on trees that straddle them.
#pragma once
#include <optional>
#include <vector>

#include "worldgen/caves.h"
#include "worldgen/terrain.h"
#include "worldgen/trees.h"

namespace bc {

struct TreeSpot { int x, y, z; TreeKind kind; uint32_t seed; };   // y = ground block it stands on

class Flora {
public:
    static constexpr int kCell = 5, kFeatureCell = 19;

    Flora(const Terrain& t, const Caves& caves) : t_(t), caves_(caves), seed_(t.seed() + 300) {}

    // Everything rooted within reach of the rectangle, back to front.
    std::vector<TreeSpot> trees(const Terrain::Area& area, int x0, int z0, int x1, int z1) const;
    // The tree of one cell; `precise` = false skips the slow checks, good enough for distant terrain.
    std::optional<TreeSpot> tree(const Terrain::Area& area, int cellX, int cellZ, bool precise = true) const;
    std::optional<TreeSpot> islandTree(const Terrain::Area& area, int cellX, int cellZ) const;   // on a floating island
    BlockState plant(int x, int z, Biome biome) const;

private:
    std::optional<TreeSpot> feature(const Terrain::Area& area, int cellX, int cellZ) const;
    TreeKind pick(const BiomeInfo& b, float r) const;

    const Terrain& t_;
    const Caves& caves_;
    uint32_t seed_;
};

}  // namespace bc
