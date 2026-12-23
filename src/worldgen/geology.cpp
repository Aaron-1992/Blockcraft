#include "worldgen/geology.h"

#include <vector>

#include "core/noise.h"

namespace bc {

int Geology::kIndex(BlockState s) {
    static const std::vector<int8_t> table = [] {
        std::vector<int8_t> t(size_t(BlockRegistry::get().stateCount()), -1);
        for (int r = 0; r < kRocks; ++r) {
            const Block& b = blockOf(B.rock[r]);
            for (int m = 0; m < b.states; ++m) t[size_t(b.first + m)] = int8_t(r);
        }
        return t;
    }();
    return table[s];
}

Geology::Geology(uint32_t seed) : seed_(seed) {
    struct Bed { BlockState rock; float weight; int thin, thick; };
    const auto& r = B.rock;
    auto pile = [&](Province p, const std::vector<Bed>& beds) {
        Rng rng(seed + 1000u + uint32_t(p));
        float total = 0;
        for (const Bed& b : beds) total += b.weight;
        for (int y = 0; y < kLayers;) {
            float w = rng.unit() * total;
            const Bed* bed = &beds.back();
            for (const Bed& b : beds) { if ((w -= b.weight) < 0) { bed = &b; break; } }
            for (int n = rng.range(bed->thin, bed->thick); n > 0 && y < kLayers; --n) piles_[size_t(p)][size_t(y++)] = bed->rock;
        }
    };
    pile(Sedimentary, {{r[Stone], 4, 10, 34}, {r[Limestone], 2, 4, 16}, {r[Sandstone], 1.2f, 3, 9}, {r[Slate], 1.6f, 4, 14}, {B.clay, 0.15f, 1, 2}, {r[Tuff], 0.5f, 2, 5}});
    pile(Igneous, {{r[Stone], 3, 12, 30}, {r[Granite], 3, 10, 34}, {r[Diorite], 1.6f, 6, 18}, {r[Andesite], 1.8f, 6, 20}});
    pile(Metamorphic, {{r[Stone], 2.6f, 10, 26}, {r[Gneiss], 3, 8, 26}, {r[Slate], 2, 5, 16}, {r[Marble], 1.1f, 3, 12}});
    const auto& t = B.dyedTerracotta;
    pile(Mesa, {{r[RedSandstone], 6, 3, 11}, {B.terracotta, 3.2f, 2, 6}, {t[Orange], 2.2f, 1, 4}, {t[Yellow], 1.2f, 1, 2}, {t[Red], 1.6f, 1, 3},
                {t[White], 1.1f, 1, 2}, {t[Brown], 1.3f, 1, 3}, {t[LightGray], 0.6f, 1, 1}});
    pile(Karst, {{r[Limestone], 6, 8, 26}, {B.chalk, 1.1f, 2, 6}, {r[Stone], 1.4f, 5, 14}, {B.travertine, 0.7f, 1, 3}});
    pile(Volcanic, {{r[Basalt], 4, 5, 18}, {r[Tuff], 2.4f, 3, 10}, {r[Andesite], 1.8f, 4, 14}, {B.scoria, 1.2f, 2, 5}});
}

Geology::Column Geology::column(int xi, int zi, const bc::Column& c, float karstRegion) const {
    const float x = float(xi), z = float(zi);
    const float ragged = 0.05f * noise::perlin2(x * (1 / 17.f), z * (1 / 17.f), seed_ + 3);
    Province p;
    if (c.volcanic + ragged > 0.42f) p = Volcanic;
    else if (c.hardness + ragged > 0.66f && c.humidity < 0.44f && c.temperature > -0.35f) p = Mesa;
    else if (karstRegion + ragged > 0.13f && c.humidity > 0.32f) p = Karst;
    else {
        const float n = noise::fbm2(x * (1 / 1100.f), z * (1 / 1100.f), 3, seed_ + 4) + ragged;
        if (c.uplift > 0.42f) p = n > 0.f ? Igneous : Metamorphic;
        else p = n > 0.16f ? Igneous : n < -0.24f ? Metamorphic : Sedimentary;
    }
    float fold = 34.f * noise::perlin2(x * (1 / 430.f), z * (1 / 430.f), seed_ + 5) + 5.f * noise::perlin2(x * (1 / 61.f), z * (1 / 61.f), seed_ + 6);
    if (p == Mesa) fold *= 0.18f;   // mesas are flat-lying
    else fold *= 1.f + 2.2f * c.uplift;
    return {piles_[size_t(p)].data(), ifloor(fold) + 256};
}

}  // namespace bc
