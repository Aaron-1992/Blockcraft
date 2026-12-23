// A chunk is a 32 x 32 column of the world, cut into sixteen cubic sections. Sections are shared: background jobs hold on
// to the ones they read, and an edit made meanwhile clones a section first (see World::setBlock).
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "core/random.h"
#include "world/block.h"
#include "world/item.h"
#include "world/store.h"
#include "worldgen/biome.h"

namespace bc {

struct ChunkPos {
    int x = 0, z = 0;
    constexpr bool operator==(const ChunkPos&) const = default;
    constexpr ChunkPos operator+(ChunkPos o) const { return {x + o.x, z + o.z}; }
    static constexpr ChunkPos of(int blockX, int blockZ) { return {blockX >> 5, blockZ >> 5}; }
};
struct ChunkPosHash {
    size_t operator()(ChunkPos p) const { return size_t((uint64_t(uint32_t(p.x)) << 32 | uint32_t(p.z)) * 0x9E3779B97F4A7C15ull >> 16); }
};

// Light of one block: sky, red, green, blue with 4 bits each.
constexpr uint16_t packLight(int sky, int r, int g, int b) { return uint16_t(sky << 12 | r << 8 | g << 4 | b); }

struct Tints { std::array<uint32_t, 25> grass, foliage, water; };   // 0xBBGGRR every 8 blocks

// What a chest or a furnace holds.
struct Container {
    std::vector<ItemStack> slots;
    int burn = 0, burnTotal = 0, cook = 0;           // furnace: ticks of fuel left, of the whole piece, of cooking done
};

struct Chunk {
    ChunkPos pos;
    std::array<StorePtr, kSections> blocks, light;
    std::array<int16_t, kChunk * kChunk> top{};      // y of the highest block that is not air, -1 = none
    std::array<Biome, 64> biomes{};                  // every 4 blocks
    Tints tints{};
    std::map<int, Container> containers;             // by blockIndex()
    bool modified = false;                           // differs from what the generator makes, so it has to be saved

    static constexpr int blockIndex(int x, int y, int z) { return y << 10 | z << 5 | x; }
    BlockState block(int x, int y, int z) const { return blocks[size_t(y >> 5)]->get(PaletteStore::index(x, y & 31, z)); }
    uint16_t lightAt(int x, int y, int z) const { const auto& l = light[size_t(y >> 5)]; return l ? l->get(PaletteStore::index(x, y & 31, z)) : 0xF000; }
    Biome biome(int x, int z) const { return biomes[size_t((z >> 2) * 8 + (x >> 2))]; }
    void findTops();
};

}  // namespace bc
