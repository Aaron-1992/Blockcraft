#include "worldgen/biome.h"

#include <array>

namespace bc {
namespace {

using T = TreeKind;
using Plants = std::vector<std::pair<BlockState, float>>;
using Trees = std::vector<std::pair<TreeKind, float>>;

Vec3 rgb(int hex) { return {float(hex >> 16 & 255) / 255.f, float(hex >> 8 & 255) / 255.f, float(hex & 255) / 255.f}; }

std::array<BiomeInfo, size_t(Biome::Count)> makeTable() {
    std::array<BiomeInfo, size_t(Biome::Count)> a;
    const Vec3 one{1, 1, 1};
    auto set = [&](Biome b, const char* name, BlockState top, BlockState under, float trees, Trees mix, Plants plants, int map, Vec3 grass, Vec3 foliage) {
        a[size_t(b)] = {name, top, under, trees, std::move(mix), std::move(plants), grass, foliage, rgb(map)};
    };
    const BlockState G = B.grass, D = B.dirt, S = B.sand;
    const auto& f = B.flower;
    enum { Poppy, Dandelion, Cornflower, Allium, Bluet, Daisy, RedTulip, OrangeTulip, WhiteTulip, PinkTulip, Lily, Orchid, Lavender, Edelweiss, Gentian, Crocus };

    set(Biome::DeepOcean, "Deep Ocean", B.gravel, B.gravel, 0, {}, {}, 0x0E2A5E, one, one);
    set(Biome::Ocean, "Ocean", S, S, 0, {}, {{B.seagrass, 0.05f}}, 0x1C4E8C, one, one);
    set(Biome::KelpForest, "Kelp Forest", B.gravel, S, 0, {}, {{B.kelp, 0.20f}, {B.seagrass, 0.12f}}, 0x1E5A78, one, one);
    set(Biome::CoralReef, "Coral Reef", S, S, 0, {}, {{B.seagrass, 0.06f}, {B.coralFan[0], 0.05f}, {B.coralFan[1], 0.05f}, {B.coralFan[2], 0.05f}, {B.coralFan[3], 0.05f}, {B.coralFan[4], 0.05f}},
        0x3FB4B0, one, one);
    set(Biome::FrozenOcean, "Frozen Ocean", B.gravel, B.gravel, 0, {}, {}, 0x9FC4DC, one, one);

    set(Biome::Beach, "Beach", S, S, 0.012f, {{T::Palm, 1}}, {{B.dryGrass, 0.01f}}, 0xE9D9A6, one, one);
    set(Biome::StonyShore, "Stony Shore", B.gravel, B.rock[Stone], 0, {}, {}, 0x8D8C88, one, one);
    set(Biome::BlackBeach, "Black Beach", B.blackSand, B.blackSand, 0, {}, {}, 0x3B3A40, one, one);
    set(Biome::Mangrove, "Mangrove", B.mud, B.mud, 0.42f, {{T::Mangrove, 1}}, {{B.shortGrass, 0.08f}, {B.reeds, 0.06f}}, 0x4C6A3A, {0.85f, 0.95f, 0.75f}, {0.85f, 1.f, 0.8f});
    set(Biome::SaltMarsh, "Salt Marsh", G, B.mud, 0.004f, {{T::Willow, 1}}, {{B.shortGrass, 0.45f}, {B.reeds, 0.16f}, {B.tallGrass, 0.12f}}, 0x7E9A5A, {1.02f, 0.98f, 0.8f}, one);

    set(Biome::IceSheet, "Ice Sheet", B.snow, B.packedIce, 0.01f, {{T::IceSpire, 1}}, {}, 0xF2F8FF, one, one);
    set(Biome::Tundra, "Tundra", G, B.permafrost, 0.006f, {{T::Bush, 1}, {T::Spruce, 0.5f}}, {{B.dryGrass, 0.05f}, {B.shortGrass, 0.06f}, {f[Crocus], 0.006f}}, 0xC9D2CC, {1.05f, 0.95f, 0.8f}, one);
    set(Biome::SnowyTaiga, "Snowy Taiga", G, D, 0.30f, {{T::Spruce, 3}, {T::TallSpruce, 1}}, {{B.fern, 0.04f}, {B.shortGrass, 0.03f}}, 0xAFC6BE, one, one);
    set(Biome::Taiga, "Taiga", B.podzol, D, 0.40f, {{T::Spruce, 3}, {T::TallSpruce, 1.6f}, {T::Birch, 0.15f}},
        {{B.fern, 0.16f}, {B.largeFern, 0.05f}, {B.shortGrass, 0.08f}, {B.berryBush, 0.012f}, {B.brownMushroom, 0.006f}, {B.mossCarpet, 0.05f}}, 0x3E6B50, one, {0.92f, 1.f, 0.95f});
    set(Biome::AlpineMeadow, "Alpine Meadow", G, D, 0.012f, {{T::Spruce, 1}, {T::Bush, 0.5f}},
        {{B.shortGrass, 0.42f}, {f[Edelweiss], 0.028f}, {f[Gentian], 0.034f}, {f[Crocus], 0.016f}, {f[Daisy], 0.022f}, {f[Dandelion], 0.016f}}, 0x7FB065, {1.f, 1.06f, 0.88f}, one);
    set(Biome::RockyPeaks, "Rocky Peaks", B.rock[Stone], B.rock[Stone], 0, {}, {}, 0x8C8882, one, one);
    set(Biome::FrozenPeaks, "Frozen Peaks", B.snow, B.snow, 0, {}, {}, 0xE8F1FA, one, one);

    set(Biome::Grassland, "Grassland", G, D, 0.012f, {{T::Oak, 2}, {T::BigOak, 1}, {T::Bush, 1}},
        {{B.shortGrass, 0.46f}, {B.tallGrass, 0.08f}, {f[Poppy], 0.006f}, {f[Dandelion], 0.010f}, {f[Cornflower], 0.006f}, {f[Daisy], 0.006f}}, 0x86B455, one, one);
    set(Biome::FlowerFields, "Flower Fields", G, D, 0.008f, {{T::Birch, 1}, {T::Oak, 1}},
        {{B.shortGrass, 0.22f}, {f[RedTulip], 0.055f}, {f[OrangeTulip], 0.05f}, {f[WhiteTulip], 0.05f}, {f[PinkTulip], 0.055f}, {f[Allium], 0.04f}, {f[Cornflower], 0.03f},
         {B.sunflower, 0.025f}, {B.peony, 0.02f}, {B.lilac, 0.02f}}, 0xB9C45C, {1.03f, 1.04f, 0.9f}, one);
    set(Biome::OakForest, "Oak Forest", G, D, 0.42f, {{T::Oak, 4}, {T::BigOak, 1.5f}, {T::Birch, 0.6f}, {T::Bush, 0.8f}},
        {{B.shortGrass, 0.22f}, {B.fern, 0.03f}, {f[Lily], 0.012f}, {B.roseBush, 0.004f}, {B.redMushroom, 0.002f}, {B.brownMushroom, 0.003f}}, 0x4F8A3C, one, one);
    set(Biome::BirchForest, "Birch Forest", G, D, 0.42f, {{T::Birch, 1}, {T::Bush, 0.12f}},
        {{B.shortGrass, 0.30f}, {f[Lily], 0.03f}, {f[Bluet], 0.02f}, {B.fern, 0.03f}, {B.lilac, 0.006f}}, 0x74A04B, one, {1.12f, 1.1f, 0.85f});
    set(Biome::MapleForest, "Maple Forest", G, D, 0.40f, {{T::Maple, 5}, {T::Oak, 0.8f}, {T::Birch, 0.8f}},
        {{B.shortGrass, 0.20f}, {B.fern, 0.05f}, {B.brownMushroom, 0.006f}, {B.berryBush, 0.01f}}, 0xC0632C, {1.08f, 0.98f, 0.8f}, {1.25f, 0.95f, 0.6f});
    set(Biome::RedwoodForest, "Redwood Forest", B.podzol, D, 0.42f, {{T::Redwood, 1}, {T::Spruce, 0.5f}, {T::Bush, 0.4f}},
        {{B.fern, 0.30f}, {B.largeFern, 0.14f}, {B.mossCarpet, 0.10f}, {B.brownMushroom, 0.006f}, {B.berryBush, 0.008f}}, 0x35603F, one, {0.9f, 1.02f, 0.85f});
    set(Biome::Heath, "Heath", G, D, 0.012f, {{T::Bush, 2}, {T::Birch, 0.4f}, {T::Spruce, 0.4f}}, {{B.heather, 0.40f}, {B.shortGrass, 0.20f}, {B.dryGrass, 0.05f}}, 0x8E6C93, {1.05f, 0.94f, 0.82f}, one);
    set(Biome::Swamp, "Swamp", G, B.mud, 0.18f, {{T::Willow, 3}, {T::Oak, 0.7f}, {T::DeadTree, 0.4f}},
        {{B.shortGrass, 0.30f}, {B.reeds, 0.10f}, {B.fern, 0.07f}, {f[Orchid], 0.014f}, {B.redMushroom, 0.005f}, {B.brownMushroom, 0.008f}}, 0x5A6B3C, {0.80f, 0.86f, 0.62f}, {0.8f, 0.9f, 0.66f});
    set(Biome::LavenderHills, "Lavender Hills", G, D, 0.010f, {{T::Oak, 1}, {T::Bush, 1.5f}}, {{f[Lavender], 0.52f}, {B.shortGrass, 0.16f}, {f[Allium], 0.02f}}, 0xA18AC4, one, one);
    set(Biome::CherryGrove, "Cherry Grove", G, D, 0.24f, {{T::Cherry, 1}}, {{B.shortGrass, 0.24f}, {f[PinkTulip], 0.03f}, {f[Bluet], 0.02f}, {B.peony, 0.008f}}, 0xF0A9C6, {1.f, 1.1f, 0.95f}, one);

    set(Biome::Savanna, "Savanna", G, D, 0.055f, {{T::Acacia, 4}, {T::Bush, 0.8f}, {T::DeadTree, 0.15f}}, {{B.shortGrass, 0.36f}, {B.dryGrass, 0.16f}, {B.tallGrass, 0.12f}}, 0xBDB155, {1.06f, 0.98f, 0.78f}, one);
    set(Biome::Shrubland, "Shrubland", G, B.coarseDirt, 0.13f, {{T::Bush, 4}, {T::Acacia, 0.5f}, {T::Oak, 0.4f}},
        {{B.dryGrass, 0.20f}, {B.shortGrass, 0.16f}, {f[Lavender], 0.03f}, {f[Poppy], 0.02f}, {B.deadBush, 0.01f}}, 0xA9A35F, {1.05f, 0.97f, 0.8f}, {0.95f, 0.95f, 0.8f});
    set(Biome::Steppe, "Steppe", G, D, 0.003f, {{T::Bush, 1}}, {{B.dryGrass, 0.34f}, {B.shortGrass, 0.30f}, {B.tallGrass, 0.05f}, {f[Poppy], 0.006f}}, 0xBFB878, {1.08f, 0.97f, 0.76f}, one);
    set(Biome::Jungle, "Jungle", G, D, 0.55f, {{T::Mahogany, 1.6f}, {T::JungleBush, 3}, {T::Palm, 0.5f}, {T::BigOak, 0.6f}},
        {{B.shortGrass, 0.30f}, {B.fern, 0.26f}, {B.largeFern, 0.10f}, {f[Orchid], 0.012f}, {B.bamboo, 0.012f}, {B.melon, 0.0008f}}, 0x2E7D28, one, {0.85f, 1.05f, 0.75f});
    set(Biome::BambooJungle, "Bamboo Jungle", B.podzol, D, 0.10f, {{T::Mahogany, 1}, {T::JungleBush, 3}}, {{B.bamboo, 0.32f}, {B.fern, 0.14f}, {B.shortGrass, 0.10f}}, 0x6FA03A, one, one);
    set(Biome::KarstJungle, "Karst Jungle", G, D, 0.36f, {{T::Mahogany, 0.6f}, {T::JungleBush, 4}, {T::Palm, 1}}, {{B.shortGrass, 0.28f}, {B.fern, 0.22f}, {B.largeFern, 0.08f}, {f[Orchid], 0.02f}}, 0x3F8A4A, one,
        {0.88f, 1.05f, 0.8f});
    set(Biome::Desert, "Desert", S, B.rock[Sandstone], 0.012f, {{T::GiantCactus, 1}, {T::DeadTree, 0.12f}}, {{B.deadBush, 0.012f}, {B.dryGrass, 0.02f}, {B.cactus, 0.004f}}, 0xE2C878, one, one);
    set(Biome::DuneSea, "Dune Sea", S, S, 0, {}, {{B.deadBush, 0.0012f}}, 0xEBCF80, one, one);
    set(Biome::Badlands, "Badlands", B.redSand, B.rock[RedSandstone], 0.008f, {{T::DeadTree, 1}, {T::GiantCactus, 1.4f}, {T::Bush, 0.4f}}, {{B.deadBush, 0.02f}, {B.dryGrass, 0.02f}}, 0xC4693A, one, one);
    set(Biome::SaltFlat, "Salt Flat", B.salt, B.salt, 0, {}, {}, 0xF4EFE6, one, one);

    set(Biome::Volcano, "Volcano", B.scoria, B.rock[Basalt], 0, {}, {}, 0x4A3A3A, one, one);
    set(Biome::AshWaste, "Ash Waste", B.ash, B.scoria, 0.02f, {{T::DeadTree, 1}}, {{B.deadBush, 0.012f}}, 0x6A6464, one, one);
    set(Biome::CrystalFields, "Crystal Fields", G, D, 0.04f, {{T::CrystalSpire, 2}, {T::Birch, 0.5f}}, {{B.shortGrass, 0.22f}, {f[Allium], 0.03f}, {f[Bluet], 0.03f}}, 0xB48AE0, {0.92f, 1.f, 1.14f}, {0.95f, 1.f, 1.2f});
    set(Biome::GlowGrove, "Glow Grove", B.mycelium, D, 0.22f, {{T::Glowcap, 3}, {T::RedMushroom, 1}, {T::BrownMushroom, 1}, {T::Willow, 0.6f}},
        {{B.glowcap, 0.05f}, {B.fern, 0.12f}, {f[Orchid], 0.03f}, {B.redMushroom, 0.012f}}, 0x4C8F92, {0.62f, 0.86f, 1.05f}, {0.62f, 0.95f, 1.1f});
    set(Biome::StonePillars, "Stone Pillars", G, D, 0.34f, {{T::Spruce, 1.4f}, {T::Oak, 1}, {T::Bush, 1}, {T::Maple, 0.3f}}, {{B.shortGrass, 0.26f}, {B.fern, 0.16f}, {B.mossCarpet, 0.05f}}, 0x5F8B63, one, one);
    set(Biome::Skylands, "Skylands", G, D, 0.10f, {{T::Cherry, 1}, {T::Birch, 1}, {T::Oak, 1}}, {{B.shortGrass, 0.34f}, {f[Bluet], 0.03f}, {f[Daisy], 0.03f}}, 0x9AD0B0, one, one);
    return a;
}

// Corner colours of the climate square, blended bilinearly: x = temperature, y = humidity
Vec3 climate(float t, float w, Vec3 coldDry, Vec3 coldWet, Vec3 mildDry, Vec3 mildWet, Vec3 hotDry, Vec3 hotWet) {
    w = clamp01(w);
    const Vec3 cold = lerp(coldDry, coldWet, w), mild = lerp(mildDry, mildWet, w), hot = lerp(hotDry, hotWet, w);
    return t < 0 ? lerp(mild, cold, clamp01(-t / 0.6f)) : lerp(mild, hot, clamp01(t / 0.6f));
}
}  // namespace

const BiomeInfo& biomeInfo(Biome b) {
    static const auto table = makeTable();
    return table[size_t(b)];
}

Vec3 grassColour(float t, float w) {
    return climate(t, w, rgb(0x8C9673), rgb(0x72927A), rgb(0xA5A466), rgb(0x6B9050), rgb(0xB8A862), rgb(0x5C943F));
}
Vec3 foliageColour(float t, float w) {
    return climate(t, w, rgb(0x6A8262), rgb(0x527660), rgb(0x838A4B), rgb(0x53783F), rgb(0x95904A), rgb(0x437C30));
}
Vec3 waterColour(float t, float w) {
    return climate(t, w, rgb(0x3A5F8A), rgb(0x35608A), rgb(0x2F6C9C), rgb(0x2B6A7C), rgb(0x2490B4), rgb(0x23938C));
}

}  // namespace bc
