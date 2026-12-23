#pragma once
#include <cstdint>
#include <vector>

#include "core/math.h"
#include "world/block.h"

namespace bc {

enum class Biome : uint8_t {
    DeepOcean, Ocean, KelpForest, CoralReef, FrozenOcean,
    Beach, StonyShore, BlackBeach, Mangrove, SaltMarsh,
    IceSheet, Tundra, SnowyTaiga, Taiga, AlpineMeadow, RockyPeaks, FrozenPeaks,
    Grassland, FlowerFields, OakForest, BirchForest, MapleForest, RedwoodForest, Heath, Swamp, LavenderHills, CherryGrove,
    Savanna, Shrubland, Steppe, Jungle, BambooJungle, KarstJungle, Desert, DuneSea, Badlands, SaltFlat,
    Volcano, AshWaste, CrystalFields, GlowGrove, StonePillars, Skylands,
    Count
};

enum class CaveBiome : uint8_t { Bare, Lush, Dripstone, Crystal, Fungal, Frost, Magma, Count };

enum class TreeKind : uint8_t {
    Oak, BigOak, Birch, Spruce, TallSpruce, Redwood, Mahogany, JungleBush, Acacia, Maple, Cherry, Willow, Palm, Mangrove,
    DeadTree, Bush, GiantCactus, RedMushroom, BrownMushroom, Glowcap, IceSpire, CrystalSpire, Boulder, FallenLog
};

struct BiomeInfo {
    const char* name;
    BlockState top, under;       // surface block and the few blocks below it
    float trees;                 // chance per 5 x 5 blocks
    std::vector<std::pair<TreeKind, float>> treeMix;
    std::vector<std::pair<BlockState, float>> plants;   // chance per block
    Vec3 grassTint, foliageTint; // multiplied onto the climate colour
    Vec3 mapColour;
};
const BiomeInfo& biomeInfo(Biome b);

// Colour of grass and leaves for a climate; continuous, so there are no seams between biomes.
Vec3 grassColour(float temperature, float humidity);
Vec3 foliageColour(float temperature, float humidity);
Vec3 waterColour(float temperature, float humidity);

}  // namespace bc
