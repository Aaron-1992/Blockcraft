#include "world/block.h"

#include <algorithm>
#include <cassert>
#include <unordered_map>

namespace bc {

const char* const kWoodNames[kWoods] = {"oak", "birch", "spruce", "redwood", "mahogany", "acacia", "maple", "cherry", "willow", "palm"};
const char* const kColourNames[kColours] = {"white", "light_gray", "gray", "black", "brown", "red", "orange", "yellow",
                                            "lime", "green", "cyan", "light_blue", "blue", "purple", "magenta", "pink"};
const char* const kRockNames[kRocks] = {"stone", "granite", "diorite", "andesite", "limestone", "sandstone", "red_sandstone",
                                        "slate", "marble", "basalt", "tuff", "gneiss"};
const char* const kOreNames[kOres] = {"coal", "copper", "iron", "gold", "lapis", "ruby", "emerald", "diamond"};
const char* const kCrystalNames[kCrystals] = {"amethyst", "aquamarine", "citrine", "rose_quartz"};

namespace {
std::string titleCase(std::string_view name) {
    std::string s(name);
    bool up = true;
    for (char& c : s) {
        if (c == '_') { c = ' '; up = true; }
        else if (up) { c = char(std::toupper(static_cast<unsigned char>(c))); up = false; }
    }
    return s;
}
}  // namespace

class RegistryBuilder {
public:
    explicit RegistryBuilder(BlockRegistry& r) : r_(r) {}

    // ---- fluent definition of one block ----
    RegistryBuilder& add(const std::string& name) {
        finish();
        cur_ = Block{};
        cur_.name = name;
        cur_.label = titleCase(name);
        flags_ = 0; emission_ = 0; absorption_ = 255;
        extra_.clear();
        open_ = true;
        return all(name);
    }
    RegistryBuilder& label(const char* l) { cur_.label = l; return *this; }
    RegistryBuilder& all(const std::string& t, Tint tint = Tint::None) { for (int f = 0; f < 6; ++f) face(f, t, tint); return *this; }
    RegistryBuilder& top(const std::string& t, Tint tint = Tint::None) { return face(3, t, tint); }
    RegistryBuilder& bottom(const std::string& t) { return face(2, t); }
    RegistryBuilder& ends(const std::string& t) { return top(t).bottom(t); }
    RegistryBuilder& front(const std::string& t) { return face(4, t); }
    RegistryBuilder& tint(Tint t) { for (auto& f : cur_.faces) f.tint = t; return *this; }
    RegistryBuilder& extra(const std::string& t) { extra_.push_back(t); return *this; }
    RegistryBuilder& shape(Shape s, int states = 1) { cur_.shape = s; cur_.states = uint8_t(states); return *this; }
    RegistryBuilder& axis() { cur_.orient = Orient::Axis; cur_.states = 3; return *this; }
    RegistryBuilder& facing() { cur_.orient = Orient::Facing; cur_.states = 4; return *this; }
    RegistryBuilder& sound(Sound s) { cur_.sound = s; return *this; }
    RegistryBuilder& mine(float hardness, Tool t = Tool::None, int tier = 0) { cur_.hardness = hardness; cur_.tool = t; cur_.tier = uint8_t(tier); return *this; }
    RegistryBuilder& drop(const std::string& d) { cur_.drop = d; return *this; }
    RegistryBuilder& category(const char* c) { cur_.category = c; return *this; }
    RegistryBuilder& light(int r, int g, int b) { emission_ = uint16_t(r << 8 | g << 4 | b); return *this; }
    RegistryBuilder& absorb(int a) { absorption_ = a; return *this; }
    RegistryBuilder& flag(int f) { flags_ |= f; return *this; }
    // The texture is turned or mirrored from block to block, so that no pattern repeats.
    RegistryBuilder& natural() { cur_.vary = Vary::Turn; return *this; }
    RegistryBuilder& layered() { cur_.vary = Vary::Mirror; return *this; }   // only sideways: it has an up and a down
    RegistryBuilder& falls() { cur_.falls = true; return *this; }
    RegistryBuilder& burns() { cur_.flammable = true; return *this; }
    RegistryBuilder& hidden() { cur_.hidden = true; return *this; }
    RegistryBuilder& plant(Shape s = Shape::Cross, int states = 1) {
        shape(s, states).sound(Sound::Grass).mine(0).category("nature").flag(kPlant);
        cur_.needsSupport = true;
        cur_.flammable = true;
        return *this;
    }
    RegistryBuilder& replaceable() { cur_.replaceable = true; return *this; }
    operator BlockState() { return finish(); }

private:
    // Names become numbers in finish(), so that only textures in use get one.
    RegistryBuilder& face(int f, const std::string& name, Tint tint = Tint::None) { face_[size_t(f)] = name; cur_.faces[size_t(f)].tint = tint; return *this; }

    uint16_t texture(const std::string& name) {
        const auto [it, fresh] = textureIndex_.try_emplace(name, uint16_t(r_.textures_.size()));
        if (fresh) r_.textures_.push_back(name);
        return it->second;
    }

    BlockState finish() {
        if (!open_) return 0;
        open_ = false;
        cur_.id = BlockId(r_.blocks_.size());
        cur_.first = BlockState(r_.info_.size());
        if (cur_.shape != Shape::Air) for (size_t f = 0; f < 6; ++f) cur_.faces[f].texture = texture(face_[f]);
        for (const std::string& name : extra_) cur_.extra.push_back(texture(name));
        for (int m = 0; m < cur_.states; ++m) r_.info_.push_back(stateInfo(m));
        r_.blocks_.push_back(cur_);
        return cur_.first;
    }

    StateInfo stateInfo(int meta) const {
        StateInfo s;
        s.block = cur_.id;
        s.meta = uint8_t(meta);
        s.shape = cur_.shape;
        int f = flags_, absorb = 0;
        switch (cur_.shape) {
            case Shape::Air: break;
            case Shape::Cube:
                f |= kSolid | kFullCube;
                if (!(f & kGlassy) && absorption_ == 255) f |= kOpaque;
                absorb = (f & kOpaque) ? 15 : 0;
                break;
            case Shape::Leaves: f |= kSolid | kFullCube | kLeaves; absorb = 1; break;
            case Shape::Slab: f |= kSolid; if (meta == 2) f |= kOpaque | kFullCube; absorb = meta == 2 ? 15 : 0; break;
            case Shape::Layer: if (meta == 7) f |= kSolid; break;
            case Shape::Liquid: absorb = 1; break;
            case Shape::Cross: case Shape::TallCross: case Shape::Crop: case Shape::Vine: case Shape::Torch:
            case Shape::Carpet: case Shape::Cluster: case Shape::SeaPlant: case Shape::Fan: break;
            default: f |= kSolid; break;
        }
        if (cur_.shape == Shape::Path) absorb = 15;
        if (cur_.replaceable) f |= kReplaceable;
        s.flags = uint16_t(f);
        s.emission = emission_;
        s.absorption = uint8_t(absorption_ != 255 ? absorption_ : absorb);
        if ((f & kWater) && s.absorption == 0) s.absorption = 1;
        return s;
    }

    BlockRegistry& r_;
    Block cur_;
    std::array<std::string, 6> face_;
    std::vector<std::string> extra_;
    std::unordered_map<std::string, uint16_t> textureIndex_;
    int flags_ = 0, absorption_ = 255;
    uint16_t emission_ = 0;
    bool open_ = false;
};

BlockRegistry::BlockRegistry() {
    RegistryBuilder d(*this);
    using S = Shape;
    d.add("air").shape(S::Air).replaceable().hidden();
    b.air = d;

    // ---- ground ----------------------------------------------------------------------------------------------------
    b.bedrock = d.add("bedrock").mine(-1).natural().category("nature");
    b.grass = d.add("grass_block").all("grass_block_side", Tint::Grass).top("grass_block_top", Tint::Grass).bottom("dirt").extra("grass_block_snow")
                  .sound(Sound::Grass).mine(0.6f, Tool::Shovel).drop("dirt").layered().flag(kRandomTick).category("nature");
    b.dirt = d.add("dirt").sound(Sound::Dirt).mine(0.5f, Tool::Shovel).natural().category("nature");
    b.coarseDirt = d.add("coarse_dirt").sound(Sound::Dirt).mine(0.5f, Tool::Shovel).natural().category("nature");
    b.podzol = d.add("podzol").all("podzol_side").top("podzol_top").bottom("dirt").sound(Sound::Grass).mine(0.5f, Tool::Shovel).drop("dirt").layered().category("nature");
    b.mycelium = d.add("mycelium").all("mycelium_side").top("mycelium_top").bottom("dirt").sound(Sound::Grass).mine(0.6f, Tool::Shovel).drop("dirt").layered().category("nature");
    b.mud = d.add("mud").sound(Sound::Dirt).mine(0.5f, Tool::Shovel).natural().category("nature");
    b.clay = d.add("clay").sound(Sound::Dirt).mine(0.6f, Tool::Shovel).drop("clay_ball*4").natural().category("nature");
    b.gravel = d.add("gravel").sound(Sound::Gravel).mine(0.6f, Tool::Shovel).natural().falls().category("nature");
    b.sand = d.add("sand").sound(Sound::Sand).mine(0.5f, Tool::Shovel).natural().falls().category("nature");
    b.redSand = d.add("red_sand").sound(Sound::Sand).mine(0.5f, Tool::Shovel).natural().falls().category("nature");
    b.blackSand = d.add("black_sand").sound(Sound::Sand).mine(0.5f, Tool::Shovel).natural().falls().category("nature");
    b.snow = d.add("snow_block").all("snow").sound(Sound::Snow).mine(0.2f, Tool::Shovel).drop("snowball*4").natural().category("nature");
    b.snowLayer = d.add("snow").label("Snow Layer").shape(S::Layer, 8).sound(Sound::Snow).mine(0.1f, Tool::Shovel).drop("snowball").natural().replaceable().category("nature");
    b.ice = d.add("ice").sound(Sound::Glass).mine(0.5f, Tool::Pickaxe).drop("-").flag(kGlassy).absorb(1).category("nature");
    b.packedIce = d.add("packed_ice").sound(Sound::Glass).mine(0.6f, Tool::Pickaxe).natural().category("nature");
    b.blueIce = d.add("blue_ice").sound(Sound::Glass).mine(1.8f, Tool::Pickaxe).natural().category("nature");
    b.moss = d.add("moss_block").all("moss").sound(Sound::Grass).mine(0.1f, Tool::Hoe).natural().category("nature");
    b.mossCarpet = d.add("moss_carpet").all("moss").shape(S::Carpet).sound(Sound::Grass).mine(0.1f, Tool::Hoe).natural().category("nature");
    b.farmland = d.add("farmland").all("dirt").top("farmland").extra("farmland_wet").shape(S::Path, 2).sound(Sound::Dirt).mine(0.6f, Tool::Shovel).drop("dirt").flag(kRandomTick).hidden();
    b.path = d.add("dirt_path").all("dirt_path_side").top("dirt_path_top").bottom("dirt").shape(S::Path).sound(Sound::Dirt).mine(0.6f, Tool::Shovel).drop("dirt").category("nature");
    b.salt = d.add("salt_block").all("salt").sound(Sound::Sand).mine(0.6f, Tool::Shovel).natural().category("nature");
    b.ash = d.add("ash_block").all("ash").sound(Sound::Sand).mine(0.4f, Tool::Shovel).natural().category("nature");
    b.chalk = d.add("chalk").mine(0.9f, Tool::Pickaxe, 1).natural().category("nature");
    b.travertine = d.add("travertine").mine(1.0f, Tool::Pickaxe, 1).natural().category("nature");
    b.obsidian = d.add("obsidian").mine(25.f, Tool::Pickaxe, 4).natural().category("nature");
    b.magma = d.add("magma_block").all("magma").mine(0.6f, Tool::Pickaxe, 1).light(8, 3, 0).natural().category("nature");
    b.scoria = d.add("scoria").mine(1.2f, Tool::Pickaxe, 1).natural().category("nature");
    b.permafrost = d.add("permafrost").sound(Sound::Dirt).mine(1.0f, Tool::Pickaxe).natural().category("nature");
    b.water = d.add("water").shape(S::Liquid, 16).sound(Sound::Water).mine(-1).tint(Tint::Water).flag(kWater).replaceable().hidden();
    b.lava = d.add("lava").shape(S::Liquid, 16).sound(Sound::Water).mine(-1).flag(kLava).light(15, 8, 2).replaceable().hidden();

    // ---- rocks and what is in them ---------------------------------------------------------------------------------
    for (int i = 0; i < kRocks; ++i) {
        const std::string n = kRockNames[i];
        d.add(n).mine(i == Gneiss ? 2.6f : i == Sandstone || i == RedSandstone ? 0.9f : 1.6f, Tool::Pickaxe, 1).category("nature");
        const bool strata = i == Sandstone || i == RedSandstone || i == Slate || i == Gneiss || i == Basalt || i == Limestone;
        strata ? d.layered() : d.natural();
        if (i == Stone) d.drop("cobblestone");
        if (i == Sandstone || i == RedSandstone) d.all(n).ends(n + "_top");
        if (i == Basalt) d.all("basalt_side").ends("basalt_top").axis();
        b.rock[i] = d;
    }
    static const char* const oreDrop[kOres] = {"coal", "raw_copper*2", "raw_iron", "raw_gold", "lapis_lazuli*4", "ruby", "emerald", "diamond"};
    static const int oreTier[kOres] = {1, 2, 2, 3, 2, 3, 3, 3};
    for (int i = 0; i < kOres; ++i) {
        const std::string n = std::string(kOreNames[i]) + "_ore";
        d.add(n).shape(S::Cube, kRocks).mine(3.f, Tool::Pickaxe, oreTier[i]).drop(oreDrop[i]).category("nature");
        for (const char* host : kRockNames) d.extra(n + "_" + host);
        d.all(n + "_stone");
        b.ore[i] = d;
    }
    static const int crystalLight[kCrystals][3] = {{7, 3, 11}, {2, 9, 10}, {11, 8, 2}, {11, 5, 6}};
    for (int i = 0; i < kCrystals; ++i) {
        const std::string n = kCrystalNames[i];
        const int* l = crystalLight[i];
        b.crystal[i] = d.add(n + "_block").sound(Sound::Crystal).mine(1.5f, Tool::Pickaxe, 1).light(l[0] / 2, l[1] / 2, l[2] / 2).natural().category("nature");
        b.cluster[i] = d.add(n + "_cluster").shape(S::Cluster, 6).sound(Sound::Crystal).mine(1.0f, Tool::Pickaxe).drop(n + "_shard*2").light(l[0], l[1], l[2]).category("nature");
    }
    b.sulfur = d.add("sulfur").sound(Sound::Gravel).mine(1.f, Tool::Pickaxe, 1).natural().category("nature");
    b.spike = d.add("stalactite").shape(S::Spike, 8).mine(1.f, Tool::Pickaxe).category("nature");
    b.icicle = d.add("icicle").shape(S::Spike, 8).sound(Sound::Glass).mine(0.3f, Tool::Pickaxe).drop("-").category("nature");

    // ---- wood ------------------------------------------------------------------------------------------------------
    for (int i = 0; i < kWoods; ++i) {
        const std::string n = kWoodNames[i];
        auto& w = b.wood[i];
        w.log = d.add(n + "_log").ends(n + "_log_top").axis().sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        w.stripped = d.add("stripped_" + n + "_log").ends("stripped_" + n + "_log_top").axis().sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        w.planks = d.add(n + "_planks").sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        const bool ownColour = i == Cherry || i == Maple;
        w.leaves = d.add(n + "_leaves").shape(S::Leaves, 2).tint(ownColour ? Tint::None : Tint::Foliage).sound(Sound::Leaves).mine(0.2f, Tool::Shears).drop("?" + n + "_sapling")
                       .burns().natural().flag(kRandomTick).category("nature");
        w.sapling = d.add(n + "_sapling").plant().flag(kRandomTick);
        w.slab = d.add(n + "_slab").all(n + "_planks").shape(S::Slab, 3).sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        w.stairs = d.add(n + "_stairs").all(n + "_planks").shape(S::Stairs, 8).sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        w.fence = d.add(n + "_fence").all(n + "_planks").shape(S::Fence).sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");
        w.door = d.add(n + "_door").all(n + "_door_bottom").extra(n + "_door_top").shape(S::Door, 16).sound(Sound::Wood).mine(3.f, Tool::Axe).burns().category("wood");
        w.trapdoor = d.add(n + "_trapdoor").shape(S::Trapdoor, 16).sound(Sound::Wood).mine(3.f, Tool::Axe).burns().category("wood");
    }
    b.deadLog = d.add("driftwood_log").ends("driftwood_log_top").axis().sound(Sound::Wood).mine(2.f, Tool::Axe).burns().category("wood");

    // ---- plants ----------------------------------------------------------------------------------------------------
    b.shortGrass = d.add("short_grass").plant().tint(Tint::Grass).replaceable().drop("?wheat_seeds");
    b.tallGrass = d.add("tall_grass").all("tall_grass_bottom").extra("tall_grass_top").plant(S::TallCross, 2).tint(Tint::Grass).replaceable().drop("?wheat_seeds");
    b.fern = d.add("fern").plant().tint(Tint::Grass).replaceable().drop("-");
    b.largeFern = d.add("large_fern").all("large_fern_bottom").extra("large_fern_top").plant(S::TallCross, 2).tint(Tint::Grass).replaceable().drop("-");
    b.deadBush = d.add("dead_bush").plant().replaceable().drop("stick");
    b.dryGrass = d.add("dry_grass").plant().replaceable().drop("-");
    b.reeds = d.add("reeds").plant().flag(kRandomTick);
    b.bamboo = d.add("bamboo").plant().sound(Sound::Wood).mine(0.4f, Tool::Axe).flag(kRandomTick);
    b.cactus = d.add("cactus").all("cactus_side").ends("cactus_top").shape(S::Cactus).sound(Sound::Wool).mine(0.4f).flag(kRandomTick).category("nature");
    b.vine = d.add("vine").plant(S::Vine, 4).tint(Tint::Foliage).replaceable().mine(0.2f, Tool::Shears).drop("-").flag(kClimbable);
    b.lilyPad = d.add("lily_pad").plant(S::LilyPad).tint(Tint::Foliage);
    b.glowVine = d.add("glow_vine").all("glow_vine").extra("glow_vine_berries").plant(S::Cross, 2).light(11, 8, 2).drop("glow_berries").flag(kClimbable);
    b.berryBush = d.add("berry_bush").all("berry_bush_0").extra("berry_bush_1").extra("berry_bush_2").plant(S::Cross, 3).drop("berries*2").flag(kRandomTick);
    b.heather = d.add("heather").plant().replaceable();
    static const char* const flowers[16] = {"poppy", "dandelion", "cornflower", "allium", "bluet", "daisy", "red_tulip", "orange_tulip",
                                            "white_tulip", "pink_tulip", "lily_of_the_valley", "blue_orchid", "lavender", "edelweiss", "gentian", "crocus"};
    for (int i = 0; i < 16; ++i) b.flower[i] = d.add(flowers[i]).plant();
    b.sunflower = d.add("sunflower").all("sunflower_bottom").extra("sunflower_top").plant(S::TallCross, 2);
    b.roseBush = d.add("rose_bush").all("rose_bush_bottom").extra("rose_bush_top").plant(S::TallCross, 2);
    b.lilac = d.add("lilac").all("lilac_bottom").extra("lilac_top").plant(S::TallCross, 2);
    b.peony = d.add("peony").all("peony_bottom").extra("peony_top").plant(S::TallCross, 2);
    b.redMushroom = d.add("red_mushroom").plant();
    b.brownMushroom = d.add("brown_mushroom").plant();
    b.glowcap = d.add("glowcap").plant().light(2, 11, 10);
    b.mushroomRed = d.add("red_mushroom_block").sound(Sound::Wood).mine(0.3f, Tool::Axe).drop("?red_mushroom").category("nature");
    b.mushroomBrown = d.add("brown_mushroom_block").sound(Sound::Wood).mine(0.3f, Tool::Axe).drop("?brown_mushroom").category("nature");
    b.mushroomGlow = d.add("glowcap_block").sound(Sound::Wood).mine(0.3f, Tool::Axe).drop("?glowcap").light(2, 10, 9).category("nature");
    b.mushroomStem = d.add("mushroom_stem").ends("mushroom_stem_top").sound(Sound::Wood).mine(0.3f, Tool::Axe).drop("-").category("nature");
    b.glowMoss = d.add("glow_moss").sound(Sound::Grass).mine(0.1f, Tool::Hoe).light(3, 7, 5).natural().category("nature");
    b.kelp = d.add("kelp").plant(S::SeaPlant, 2).extra("kelp_top").flag(kWater);
    b.seagrass = d.add("seagrass").plant(S::SeaPlant).flag(kWater).drop("-");
    static const char* const corals[5] = {"tube", "brain", "bubble", "fire", "horn"};
    for (int i = 0; i < 5; ++i) {
        b.coral[i] = d.add(std::string(corals[i]) + "_coral_block").mine(1.5f, Tool::Pickaxe, 1).category("nature");
        b.coralFan[i] = d.add(std::string(corals[i]) + "_coral").plant(S::SeaPlant).flag(kWater);
    }
    b.pumpkin = d.add("pumpkin").all("pumpkin_side").ends("pumpkin_top").sound(Sound::Wood).mine(1.f, Tool::Axe).category("nature");
    b.melon = d.add("melon").all("melon_side").ends("melon_top").sound(Sound::Wood).mine(1.f, Tool::Axe).drop("melon_slice*5").category("nature");
    b.jackLantern = d.add("jack_o_lantern").label("Jack o'Lantern").all("pumpkin_side").ends("pumpkin_top").front("jack_o_lantern").facing()
                        .sound(Sound::Wood).mine(1.f, Tool::Axe).light(15, 11, 5).category("decoration");
    auto crop = [&](const char* name, const char* drop) -> BlockState {
        d.add(name).plant(S::Crop, 8).drop(drop).flag(kRandomTick).hidden();
        d.all(std::string(name) + "_0");
        for (int i = 0; i < 4; ++i) d.extra(std::string(name) + "_" + std::to_string(i));
        return d;
    };
    b.wheat = crop("wheat", "wheat_sheaf");
    b.carrots = crop("carrots", "carrot*3");
    b.potatoes = crop("potatoes", "potato*3");

    // ---- building blocks -------------------------------------------------------------------------------------------
    auto stoneLike = [&](const std::string& name, float hardness = 1.8f) -> RegistryBuilder& { return d.add(name).mine(hardness, Tool::Pickaxe, 1); };
    b.cobblestone = stoneLike("cobblestone").natural();
    b.mossyCobblestone = stoneLike("mossy_cobblestone").natural();
    b.stoneBricks = stoneLike("stone_bricks");
    b.mossyStoneBricks = stoneLike("mossy_stone_bricks");
    b.crackedStoneBricks = stoneLike("cracked_stone_bricks");
    b.chiseledStone = stoneLike("chiseled_stone_bricks");
    b.smoothStone = stoneLike("smooth_stone");
    for (int i = 0; i < kRocks; ++i) {
        const std::string n = kRockNames[i];
        if (i == Stone) { b.polished[i] = b.smoothStone; b.rockBricks[i] = b.stoneBricks; continue; }
        b.polished[i] = stoneLike("polished_" + n);
        b.rockBricks[i] = stoneLike(n + "_bricks");
    }
    b.bricks = stoneLike("bricks");
    b.mudBricks = stoneLike("mud_bricks", 1.4f);
    b.marblePillar = stoneLike("marble_pillar").ends("marble_pillar_top").axis();
    b.cutSandstone = stoneLike("cut_sandstone", 0.9f).ends("sandstone_top");
    b.chiseledSandstone = stoneLike("chiseled_sandstone", 0.9f).ends("sandstone_top");
    b.thatch = d.add("thatch").sound(Sound::Grass).mine(0.5f, Tool::Hoe).burns();
    b.glass = d.add("glass").sound(Sound::Glass).mine(0.3f).drop("-").flag(kGlassy).absorb(0);
    b.ironBars = d.add("iron_bars").shape(S::Pane).sound(Sound::Metal).mine(3.f, Tool::Pickaxe, 1);
    for (int i = 0; i < kColours; ++i) {
        const std::string c = kColourNames[i];
        b.wool[i] = d.add(c + "_wool").sound(Sound::Wool).mine(0.8f, Tool::Shears).burns().category("colour");
        b.carpet[i] = d.add(c + "_carpet").all(c + "_wool").shape(S::Carpet).sound(Sound::Wool).mine(0.1f).burns().category("colour");
        b.concrete[i] = d.add(c + "_concrete").mine(1.8f, Tool::Pickaxe, 1).category("colour");
        b.dyedTerracotta[i] = d.add(c + "_terracotta").mine(1.3f, Tool::Pickaxe, 1).natural().category("colour");
        b.glazed[i] = d.add(c + "_glazed_terracotta").mine(1.4f, Tool::Pickaxe, 1).facing().category("colour");
        b.stainedGlass[i] = d.add(c + "_stained_glass").sound(Sound::Glass).mine(0.3f).drop("-").flag(kGlassy).absorb(0).category("colour");
        b.bed[i] = d.add(c + "_bed").all("bed_side").top(c + "_bed").bottom("oak_planks").extra("bed_head").shape(S::Bed, 8).sound(Sound::Wood).mine(0.2f).burns().category("decoration");
    }
    b.terracotta = d.add("terracotta").mine(1.3f, Tool::Pickaxe, 1).natural().category("colour");
    b.bookshelf = d.add("bookshelf").ends("oak_planks").sound(Sound::Wood).mine(1.5f, Tool::Axe).drop("book*3").burns().category("decoration");
    b.hay = d.add("hay_bale").all("hay_side").ends("hay_top").axis().sound(Sound::Grass).mine(0.5f, Tool::Hoe).burns();
    static const char* const metals[4] = {"copper_block", "iron_block", "gold_block", "diamond_block"};
    for (int i = 0; i < 4; ++i) b.metal[i] = d.add(metals[i]).sound(Sound::Metal).mine(4.f, Tool::Pickaxe, i == 3 ? 3 : 2);

    struct Cut { const char* name; const char* texture; };
    static const Cut cuts[8] = {{"stone", "smooth_stone"}, {"cobblestone", "cobblestone"}, {"stone_brick", "stone_bricks"}, {"sandstone", "sandstone_top"},
                                {"red_sandstone", "red_sandstone_top"}, {"brick", "bricks"}, {"marble", "polished_marble"}, {"slate", "slate_bricks"}};
    for (int i = 0; i < 8; ++i) {
        b.slab[i] = stoneLike(std::string(cuts[i].name) + "_slab").all(cuts[i].texture).shape(S::Slab, 3);
        b.stairs[i] = stoneLike(std::string(cuts[i].name) + "_stairs").all(cuts[i].texture).shape(S::Stairs, 8);
    }
    static const Cut walls[6] = {{"cobblestone", "cobblestone"}, {"mossy_cobblestone", "mossy_cobblestone"}, {"stone_brick", "stone_bricks"},
                                 {"sandstone", "sandstone"}, {"brick", "bricks"}, {"slate", "slate_bricks"}};
    for (int i = 0; i < 6; ++i) b.wall[i] = stoneLike(std::string(walls[i].name) + "_wall").all(walls[i].texture).shape(S::Wall);

    // ---- working blocks --------------------------------------------------------------------------------------------
    b.craftingTable = d.add("crafting_table").all("crafting_table_side").top("crafting_table_top").bottom("oak_planks").front("crafting_table_front").sound(Sound::Wood)
                          .mine(2.5f, Tool::Axe).burns().category("decoration");
    b.furnace = d.add("furnace").all("furnace_side").ends("furnace_top").front("furnace_front").facing().mine(3.5f, Tool::Pickaxe, 1).category("decoration");
    b.furnaceLit = d.add("furnace_lit").all("furnace_side").ends("furnace_top").front("furnace_front_lit").facing().mine(3.5f, Tool::Pickaxe, 1).drop("furnace").light(13, 8, 3).hidden();
    b.chest = d.add("chest").all("chest_side").ends("chest_top").front("chest_front").shape(S::Chest, 4).sound(Sound::Wood).mine(2.5f, Tool::Axe).burns().category("decoration");
    b.torch = d.add("torch").shape(S::Torch, 5).sound(Sound::Wood).mine(0).light(14, 10, 5).category("decoration");
    b.lantern = d.add("lantern").shape(S::Lantern, 2).sound(Sound::Metal).mine(1.f, Tool::Pickaxe).light(15, 11, 6).category("decoration");
    b.ladder = d.add("ladder").shape(S::Ladder, 4).sound(Sound::Wood).mine(0.4f, Tool::Axe).flag(kClimbable).burns().category("decoration");
    b.tnt = d.add("tnt").label("TNT").all("tnt_side").top("tnt_top").bottom("tnt_bottom").sound(Sound::Grass).mine(0).burns().category("decoration");
    b.lamp = d.add("crystal_lamp").sound(Sound::Glass).mine(0.3f).light(14, 13, 11).category("decoration");
    b.campfire = d.add("campfire").shape(S::Layer, 1).all("campfire").sound(Sound::Wood).mine(1.f, Tool::Axe).light(14, 8, 3).hidden();
}

const BlockRegistry& BlockRegistry::get() {
    static const BlockRegistry r;
    return r;
}

const Block* BlockRegistry::find(std::string_view name) const {
    static const auto index = [this] {
        std::unordered_map<std::string_view, const Block*> m;
        for (const Block& x : blocks_) m.emplace(x.name, &x);
        return m;
    }();
    const auto it = index.find(name);
    return it == index.end() ? nullptr : it->second;
}

const Blocks& B = BlockRegistry::get().b;
static const StateInfo* const statesPtr = &BlockRegistry::get().info(0);
const StateInfo* const& kStates = statesPtr;

}  // namespace bc
