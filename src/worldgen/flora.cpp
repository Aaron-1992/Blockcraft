#include "worldgen/flora.h"

#include "core/noise.h"

namespace bc {

TreeKind Flora::pick(const BiomeInfo& b, float r) const {
    float total = 0;
    for (const auto& [kind, w] : b.treeMix) total += w;
    r *= total;
    for (const auto& [kind, w] : b.treeMix)
        if ((r -= w) < 0) return kind;
    return b.treeMix.back().first;
}

std::optional<TreeSpot> Flora::tree(const Terrain::Area& area, int cx, int cz, bool precise) const {
    Rng rng(seed_, cx, cz, 11);
    const int x = cx * kCell + rng.range(0, kCell - 1), z = cz * kCell + rng.range(0, kCell - 1);
    const float roll = rng.unit();
    if (roll > 0.9f) return {};
    const Column c = area.at(x, z);
    const BiomeInfo& b = biomeInfo(c.biome);
    if (b.treeMix.empty() || c.lava) return {};

    // One cell in four may carry a giant; the others make room for it.
    const bool host = (hash2(cx >> 1, cz >> 1, seed_ + 12) & 3) == uint32_t((cx & 1) | (cz & 1) << 1);
    TreeKind kind = pick(b, rng.unit());
    if (host) for (int k = 0; k < 2 && !isLarge(kind); ++k) kind = pick(b, rng.unit());
    if (isLarge(kind) && !host) {
        if (!rng.chance(0.25f)) return {};
        kind = TreeKind::Bush;
    }
    // woods have clearings
    const float clearing = noise::fbm2(float(x) * (1 / 61.f), float(z) * (1 / 61.f), 2, seed_ + 13);
    if (roll > b.trees * (isLarge(kind) ? 2.1f : 1.f) * smoothstep(-0.46f, -0.05f, clearing)) return {};

    const bool wades = kind == TreeKind::Mangrove || kind == TreeKind::Willow;
    if (c.wet() && !(wades && c.waterTop - c.ground() <= 2)) return {};
    if (c.bank < (isLarge(kind) ? 4.f : 1.5f) || c.slope > 1.35f) return {};
    const int y = precise ? t_.groundAt(c, x, z) : c.ground();
    if (precise && caves_.openNearSurface(x, y, z, c)) return {};
    return TreeSpot{x, y, z, kind, rng.next()};
}

std::optional<TreeSpot> Flora::feature(const Terrain::Area& area, int cx, int cz) const {
    Rng rng(seed_, cx, cz, 21);
    const int x = cx * kFeatureCell + rng.range(0, kFeatureCell - 1), z = cz * kFeatureCell + rng.range(0, kFeatureCell - 1);
    const float roll = rng.unit();
    if (roll > 0.5f) return {};
    const Column c = area.at(x, z);
    if (c.wet() || c.slope > 0.7f) return {};
    float boulders = 0, logs = 0;
    switch (c.biome) {
        case Biome::Tundra: case Biome::AlpineMeadow: case Biome::StonyShore: boulders = 0.40f; break;
        case Biome::Heath: case Biome::Steppe: case Biome::RockyPeaks: boulders = 0.20f; break;
        case Biome::Taiga: case Biome::SnowyTaiga: boulders = 0.24f; logs = 0.22f; break;
        case Biome::RedwoodForest: case Biome::OakForest: case Biome::Swamp: boulders = 0.05f; logs = 0.38f; break;
        case Biome::Grassland: case Biome::BirchForest: case Biome::MapleForest: boulders = 0.05f; logs = 0.10f; break;
        default: return {};
    }
    const int y = t_.groundAt(c, x, z);
    if (caves_.openNearSurface(x, y, z, c)) return {};
    if (roll < boulders) return TreeSpot{x, y, z, TreeKind::Boulder, rng.next()};
    if (roll < boulders + logs && c.slope < 0.25f) return TreeSpot{x, y, z, TreeKind::FallenLog, rng.next()};
    return {};
}

std::optional<TreeSpot> Flora::islandTree(const Terrain::Area& area, int cx, int cz) const {
    Rng rng(seed_, cx, cz, 31);
    const BiomeInfo& b = biomeInfo(Biome::Skylands);
    if (!rng.chance(b.trees)) return {};
    const int x = cx * kCell + rng.range(0, kCell - 1), z = cz * kCell + rng.range(0, kCell - 1);
    const Column c = area.at(x, z);
    if (!c.hasIsland() || c.islandTop - c.islandBottom < 6.f || c.islandWater >= 0) return {};
    return TreeSpot{x, ifloor(c.islandTop), z, pick(b, rng.unit()), rng.next()};
}

std::vector<TreeSpot> Flora::trees(const Terrain::Area& area, int x0, int z0, int x1, int z1) const {
    std::vector<TreeSpot> out;
    for (int cz = floorDiv(z0 - kTreeReach, kFeatureCell); cz <= floorDiv(z1 + kTreeReach, kFeatureCell); ++cz)
        for (int cx = floorDiv(x0 - kTreeReach, kFeatureCell); cx <= floorDiv(x1 + kTreeReach, kFeatureCell); ++cx)
            if (const auto s = feature(area, cx, cz)) out.push_back(*s);
    for (int cz = floorDiv(z0 - kTreeReach, kCell); cz <= floorDiv(z1 + kTreeReach, kCell); ++cz)
        for (int cx = floorDiv(x0 - kTreeReach, kCell); cx <= floorDiv(x1 + kTreeReach, kCell); ++cx) {
            if (const auto s = tree(area, cx, cz)) out.push_back(*s);
            if (const auto s = islandTree(area, cx, cz)) out.push_back(*s);
        }
    return out;
}

BlockState Flora::plant(int x, int z, Biome biome) const {
    const BiomeInfo& b = biomeInfo(biome);
    if (b.plants.empty()) return 0;
    float r = hashFloat(hash2(x, z, seed_ + 41));
    int k = 0;
    for (const auto& [state, chance] : b.plants) {   // every kind has its own patches where it is common
        const float patch = noise::perlin2(float(x) * (1 / 15.f), float(z) * (1 / 15.f), seed_ + 50u + uint32_t(k++));
        r -= chance * 2.f * smoothstep(-0.30f, 0.32f, patch);
        if (r < 0) return state;
    }
    return 0;
}

}  // namespace bc
