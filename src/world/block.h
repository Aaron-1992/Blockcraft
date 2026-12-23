// The block registry. A block has one or more states (rotation, growth, water level ...); worlds store state numbers.
// Hot loops never touch strings or Block objects, they look at the flat StateInfo table.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bc {

using BlockState = uint16_t;   // 0 is air
using BlockId = uint16_t;

enum class Shape : uint8_t {
    Air, Cube, Leaves, Cross, TallCross, Crop, Slab, Stairs, Fence, Wall, Pane, Door, Trapdoor, Ladder, Vine,
    Torch, Layer, Carpet, Liquid, Cactus, Lantern, Chest, Bed, LilyPad, Spike, Cluster, Path, SeaPlant, Fan
};
// What the extra states of a cube mean.
enum class Orient : uint8_t { None, Axis, Facing };
enum class Sound : uint8_t { Stone, Dirt, Grass, Sand, Gravel, Wood, Glass, Wool, Metal, Snow, Leaves, Water, Crystal, Count };
enum class Tool : uint8_t { None, Pickaxe, Axe, Shovel, Hoe, Shears, Sword };
enum class Tint : uint8_t { None, Grass, Foliage, Water };
enum class Vary : uint8_t { None, Mirror, Turn };   // how the texture may differ from block to block

// Faces: 0 = -X west, 1 = +X east, 2 = -Y down, 3 = +Y up, 4 = -Z north, 5 = +Z south
constexpr int kFaceX[6] = {-1, 1, 0, 0, 0, 0}, kFaceY[6] = {0, 0, -1, 1, 0, 0}, kFaceZ[6] = {0, 0, 0, 0, -1, 1};
constexpr int opposite(int face) { return face ^ 1; }
// Horizontal facing as stored in block states: 0 north (-Z), 1 east (+X), 2 south (+Z), 3 west (-X)
constexpr int kFacingFace[4] = {4, 1, 5, 0};
constexpr int kFacingX[4] = {0, 1, 0, -1}, kFacingZ[4] = {-1, 0, 1, 0};

struct FaceTexture {
    uint16_t texture = 0;     // number in Blocks::textureNames
    Tint tint = Tint::None;
};

struct Block {
    BlockId id = 0;
    BlockState first = 0;     // first state
    uint8_t states = 1;
    Shape shape = Shape::Cube;
    Orient orient = Orient::None;
    Sound sound = Sound::Stone;
    Tool tool = Tool::None;
    uint8_t tier = 0;         // tool tier needed to get a drop; 0 = by hand
    float hardness = 1.f;     // see breakSeconds(); < 0 = unbreakable
    bool replaceable = false; // building into it is allowed (grass, water, snow)
    bool needsSupport = false;   // pops off when the block below goes
    bool falls = false;
    Vary vary = Vary::None;
    bool flammable = false;
    bool hidden = false;      // not offered in the creative inventory
    std::string name, label;
    std::string drop;         // item name; empty = itself, "-" = nothing
    std::string category = "building";
    std::array<FaceTexture, 6> faces{};
    std::vector<uint16_t> extra;   // more textures: growth stages, door halves ...
};

enum StateFlag : uint16_t {
    kOpaque = 1,          // a full cube you cannot see through: hides neighbouring faces, blocks light
    kSolid = 2,           // has collision
    kFullCube = 4,        // greedy meshing applies
    kLeaves = 8,
    kWater = 16,          // is or stands in water
    kLava = 32,
    kReplaceable = 64,
    kRandomTick = 128,
    kGlassy = 256,        // blended, hides faces of its own kind
    kPlant = 512,
    kClimbable = 1024,
};

struct StateInfo {
    BlockId block = 0;
    uint8_t meta = 0;
    Shape shape = Shape::Air;
    uint16_t flags = 0;
    uint16_t emission = 0;     // 0x0RGB, 4 bits each
    uint8_t absorption = 0;    // light lost per block, 15 = opaque
};

enum Wood { Oak, Birch, Spruce, Redwood, Mahogany, Acacia, Maple, Cherry, Willow, Palm, kWoods };
enum Colour { White, LightGray, Gray, Black, Brown, Red, Orange, Yellow, Lime, Green, Cyan, LightBlue, Blue, Purple, Magenta, Pink, kColours };
enum Rock { Stone, Granite, Diorite, Andesite, Limestone, Sandstone, RedSandstone, Slate, Marble, Basalt, Tuff, Gneiss, kRocks };
enum Ore { Coal, Copper, Iron, Gold, Lapis, Ruby, Emerald, Diamond, kOres };
enum Crystal { Amethyst, Aquamarine, Citrine, RoseQuartz, kCrystals };
extern const char* const kWoodNames[kWoods];
extern const char* const kColourNames[kColours];
extern const char* const kRockNames[kRocks];
extern const char* const kOreNames[kOres];
extern const char* const kCrystalNames[kCrystals];

// First states of all blocks the code refers to by name.
struct Blocks {
    BlockState air = 0;
    // ground
    BlockState bedrock, grass, dirt, coarseDirt, podzol, mycelium, mud, clay, gravel, sand, redSand, blackSand, snow, snowLayer;
    BlockState ice, packedIce, blueIce, moss, mossCarpet, farmland, path, salt, ash, chalk, travertine, obsidian, magma, scoria, permafrost;
    BlockState water, lava;
    BlockState rock[kRocks], ore[kOres];   // ore state = ore + host rock
    BlockState crystal[kCrystals], cluster[kCrystals];
    BlockState sulfur, spike, icicle;
    // wood
    struct WoodSet { BlockState log, stripped, planks, leaves, sapling, slab, stairs, fence, door, trapdoor; } wood[kWoods];
    BlockState deadLog;
    // plants
    BlockState shortGrass, tallGrass, fern, largeFern, deadBush, dryGrass, reeds, bamboo, cactus, vine, lilyPad, glowVine, berryBush, heather;
    BlockState flower[16];
    BlockState sunflower, roseBush, lilac, peony;
    BlockState redMushroom, brownMushroom, glowcap, mushroomRed, mushroomBrown, mushroomGlow, mushroomStem, glowMoss;
    BlockState kelp, seagrass, coral[5], coralFan[5];
    BlockState pumpkin, melon, jackLantern, wheat, carrots, potatoes;
    // building
    BlockState cobblestone, mossyCobblestone, stoneBricks, mossyStoneBricks, crackedStoneBricks, chiseledStone, smoothStone;
    BlockState polished[kRocks], rockBricks[kRocks];
    BlockState bricks, mudBricks, marblePillar, cutSandstone, chiseledSandstone, thatch;
    BlockState glass, ironBars, stainedGlass[kColours], wool[kColours], carpet[kColours], concrete[kColours], terracotta, dyedTerracotta[kColours], glazed[kColours];
    BlockState bookshelf, hay, metal[4];   // copper, iron, gold, diamond
    BlockState slab[8], stairs[8], wall[6];
    // working blocks
    BlockState craftingTable, furnace, furnaceLit, chest, torch, lantern, ladder, bed[kColours], tnt, lamp, campfire;
};

class BlockRegistry {
public:
    static const BlockRegistry& get();

    const std::vector<Block>& all() const { return blocks_; }
    const Block& of(BlockState s) const { return blocks_[info_[s].block]; }
    const Block* find(std::string_view name) const;
    const StateInfo& info(BlockState s) const { return info_[s]; }
    int stateCount() const { return int(info_.size()); }
    const std::vector<std::string>& textureNames() const { return textures_; }

    Blocks b{};

private:
    friend class RegistryBuilder;
    BlockRegistry();
    std::vector<Block> blocks_;
    std::vector<StateInfo> info_;
    std::vector<std::string> textures_;
};

// Shorthands used all over the code.
extern const Blocks& B;
extern const StateInfo* const& kStates;
inline const StateInfo& info(BlockState s) { return kStates[s]; }
inline bool hasFlag(BlockState s, uint16_t f) { return (kStates[s].flags & f) != 0; }
inline const Block& blockOf(BlockState s) { return BlockRegistry::get().of(s); }

// Orientation helpers
inline BlockState withAxis(BlockState first, int axis) { return BlockState(first + axis); }          // 0 = Y, 1 = X, 2 = Z
inline BlockState oreIn(BlockState ore, Rock host) { return BlockState(ore + int(host)); }

}  // namespace bc
